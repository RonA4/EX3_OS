#include "../part5/reactor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <math.h>
#include <signal.h>

#define PORT "9032"
#define MAX_CLIENTS 100

typedef struct {
    double x, y;
} Point;

typedef struct {
    Point* points;
    int size;
    int capacity;
    int expected_points;
    int reading_points;
} Graph;

typedef struct {
    int fd;
    Graph graph;
    int active;
} Client;

// Global variables for the server
Client clients[MAX_CLIENTS];
int listener_fd;
void* global_reactor = NULL;

// Function prototypes
void init_graph(Graph* g);
void free_graph(Graph* g);
void clear_graph(Graph* g);
void add_point(Graph* g, double x, double y);
void remove_point(Graph* g, double x, double y);
double convex_hull_area(Graph* g);
void *get_in_addr(struct sockaddr *sa);
int get_listener_socket(void);
Client* find_client(int fd);
void add_client(int fd);
void remove_client(int fd);
void send_to_client(int fd, const char *msg);
int process_graph_command(Client* client, const char* msg);
void handle_listener_activity(int listener);
void handle_client_activity(int client_fd);
void cleanup_server(int sig);

void init_graph(Graph* g) {
    g->capacity = 10;
    g->size = 0;
    g->expected_points = 0;
    g->reading_points = 0;
    g->points = malloc(g->capacity * sizeof(Point));
}

void free_graph(Graph* g) {
    if (g->points) free(g->points);
    g->points = NULL;
    g->size = g->capacity = g->expected_points = g->reading_points = 0;
}

void clear_graph(Graph* g) {
    g->size = g->reading_points = 0;
}

void add_point(Graph* g, double x, double y) {
    if (g->size >= g->capacity) {
        g->capacity *= 2;
        g->points = realloc(g->points, g->capacity * sizeof(Point));
    }
    g->points[g->size++] = (Point){x, y};
}

void remove_point(Graph* g, double x, double y) {
    for (int i = 0; i < g->size; ++i) {
        if (fabs(g->points[i].x - x) < 1e-6 && fabs(g->points[i].y - y) < 1e-6) {
            g->points[i] = g->points[g->size - 1];
            g->size--;
            return;
        }
    }
}

double cross(Point O, Point A, Point B) {
    return (A.x - O.x)*(B.y - O.y) - (A.y - O.y)*(B.x - O.x);
}

int compare_points(const void* a, const void* b) {
    Point* p1 = (Point*)a;
    Point* p2 = (Point*)b;
    if (p1->x != p2->x) return (p1->x < p2->x) ? -1 : 1;
    return (p1->y < p2->y) ? -1 : 1;
}

double convex_hull_area(Graph* g) {
    if (g->size < 3) return 0.0;
    Point* pts = malloc(g->size * sizeof(Point));
    memcpy(pts, g->points, g->size * sizeof(Point));
    qsort(pts, g->size, sizeof(Point), compare_points);
    Point* hull = malloc(2 * g->size * sizeof(Point));
    int k = 0;
    for (int i = 0; i < g->size; ++i) {
        while (k >= 2 && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }
    for (int i = g->size - 2, t = k+1; i >= 0; --i) {
        while (k >= t && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }
    double area = 0.0;
    for (int i = 0; i < k-1; ++i)
        area += (hull[i].x * hull[i+1].y - hull[i+1].x * hull[i].y);
    free(pts);
    free(hull);
    return fabs(area) / 2.0;
}

void *get_in_addr(struct sockaddr *sa) {
    return (sa->sa_family == AF_INET) ? (void*)&(((struct sockaddr_in*)sa)->sin_addr)
                                      : (void*)&(((struct sockaddr_in6*)sa)->sin6_addr);
}

int get_listener_socket(void) {
    int listener, yes = 1, rv;
    struct addrinfo hints, *ai, *p;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    if ((rv = getaddrinfo(NULL, PORT, &hints, &ai)) != 0) {
        fprintf(stderr, "server: %s\n", gai_strerror(rv));
        exit(1);
    }
    for(p = ai; p != NULL; p = p->ai_next) {
        if ((listener = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) < 0) continue;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int));
        if (bind(listener, p->ai_addr, p->ai_addrlen) < 0) {
            close(listener);
            continue;
        }
        break;
    }
    freeaddrinfo(ai);
    if (p == NULL) {
        fprintf(stderr, "Failed to bind to any address.\n");
        return -1;
    }
    if (listen(listener, 10) == -1) {
        perror("listen");
        return -1;
    }
    return listener;
}

Client* find_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd && clients[i].active) return &clients[i];
    }
    return NULL;
}

void add_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].active) {
            clients[i].fd = fd;
            clients[i].active = 1;
            init_graph(&clients[i].graph);
            printf("Client %d added to server\n", fd);
            break;
        }
    }
}

void remove_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd && clients[i].active) {
            free_graph(&clients[i].graph);
            clients[i].active = 0;
            clients[i].fd = 0;
            printf("Client %d removed from server\n", fd);
            break;
        }
    }
}

void send_to_client(int fd, const char *msg) {
    printf("Sending to client %d: '%s'", fd, msg);
    ssize_t bytes_sent = send(fd, msg, strlen(msg), 0);
    if (bytes_sent == -1) {
        perror("send failed");
        printf("Failed to send to client %d\n", fd);
        // Remove client if send fails
        removeFdFromReactor(global_reactor, fd);
        remove_client(fd);
        close(fd);
    } else {
        printf("Sent %zd bytes to client %d\n", bytes_sent, fd);
    }
}

int process_graph_command(Client* client, const char* msg) {
    char response[1024];
    
    // Handle Newgraph command
    if (strncmp(msg, "Newgraph ", 9) == 0) {
        int n;
        if (sscanf(msg, "Newgraph %d", &n) == 1) {
            clear_graph(&client->graph);
            client->graph.expected_points = n;
            snprintf(response, sizeof(response), "SERVER: Graph initialized for %d points\n", n);
            printf("Client %d: Initialized graph for %d points\n", client->fd, n);
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Newgraph format\n");
        }
        send_to_client(client->fd, response);
        return 1;
    }
    
    // Handle point input during initial graph setup
    if (client->graph.expected_points > 0 && client->graph.reading_points < client->graph.expected_points) {
        double x, y;
        if (sscanf(msg, "%lf %lf", &x, &y) == 2) {
            add_point(&client->graph, x, y);
            client->graph.reading_points++;
            snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) added. %d/%d points\n",
                     x, y, client->graph.reading_points, client->graph.expected_points);
            printf("Client %d: Added point (%.2f, %.2f) [%d/%d]\n", 
                   client->fd, x, y, client->graph.reading_points, client->graph.expected_points);
            send_to_client(client->fd, response);
            return 1;
        }
    }
    
    // Handle Convex Hull calculation
    if (strcmp(msg, "CH") == 0) {
        double area = convex_hull_area(&client->graph);
        snprintf(response, sizeof(response), "SERVER: Convex Hull Area: %.6f\n", area);
        printf("Client %d: Convex Hull Area calculated: %.6f\n", client->fd, area);
        send_to_client(client->fd, response);
        return 1;
    }
    
    // Handle Newpoint command
    if (strncmp(msg, "Newpoint ", 9) == 0) {
        double x, y;
        if (sscanf(msg, "Newpoint %lf,%lf", &x, &y) == 2) {
            add_point(&client->graph, x, y);
            snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) added\n", x, y);
            printf("Client %d: Added new point (%.2f, %.2f)\n", client->fd, x, y);
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Newpoint format\n");
        }
        send_to_client(client->fd, response);
        return 1;
    }
    
    // Handle Removepoint command
    if (strncmp(msg, "Removepoint ", 12) == 0) {
        double x, y;
        if (sscanf(msg, "Removepoint %lf,%lf", &x, &y) == 2) {
            int old_size = client->graph.size;
            remove_point(&client->graph, x, y);
            if (client->graph.size < old_size) {
                snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) removed\n", x, y);
                printf("Client %d: Removed point (%.2f, %.2f)\n", client->fd, x, y);
            } else {
                snprintf(response, sizeof(response), "SERVER: Error - Point (%.2f, %.2f) not found\n", x, y);
                printf("Client %d: Point (%.2f, %.2f) not found for removal\n", client->fd, x, y);
            }
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Removepoint format\n");
        }
        send_to_client(client->fd, response);
        return 1;
    }
    
    return 0; // Unknown command
}

// Reactor callback for listener socket
void handle_listener_activity(int listener) {
    printf(" New connection attempt on listener %d\n", listener);
    
    struct sockaddr_storage remoteaddr;
    socklen_t addrlen = sizeof(remoteaddr);
    char remoteIP[INET6_ADDRSTRLEN];
    
    int newfd = accept(listener, (struct sockaddr *)&remoteaddr, &addrlen);
    if (newfd == -1) {
        perror("accept");
        return;
    }
    
    // Add new client to reactor
    addFdToReactor(global_reactor, newfd, handle_client_activity);
    add_client(newfd);
    
    printf("New connection from %s on socket %d\n",
           inet_ntop(remoteaddr.ss_family,
           get_in_addr((struct sockaddr*)&remoteaddr),
           remoteIP, INET6_ADDRSTRLEN), newfd);
    
    // Send welcome message
    send_to_client(newfd, "SERVER: Welcome to Graph Server with Convex Hull support!\n");
}

// Reactor callback for client sockets
void handle_client_activity(int client_fd) {
    printf(" Activity on client socket %d\n", client_fd);
    
    char buf[256];
    int nbytes = recv(client_fd, buf, sizeof(buf), 0);
    
    if (nbytes <= 0) {
        // Client disconnected or error
        if (nbytes == 0) {
            printf("🔌 Socket %d hung up\n", client_fd);
        } else {
            perror("recv");
        }
        
        // Clean up client
        removeFdFromReactor(global_reactor, client_fd);
        remove_client(client_fd);
        close(client_fd);
        return;
    }
    
    // Process the message
    buf[nbytes] = '\0';
    
    // Remove newlines
    char *newline = strchr(buf, '\n'); 
    if (newline) *newline = '\0';
    newline = strchr(buf, '\r'); 
    if (newline) *newline = '\0';
    
    printf("📨 Client %d sent: '%s'\n", client_fd, buf);
    
    // Find client and process command
    Client* client = find_client(client_fd);
    if (client) {
        if (!process_graph_command(client, buf)) {
            send_to_client(client_fd, "SERVER: Unknown command. Try: Newgraph <n>, CH, Newpoint <x>,<y>, Removepoint <x>,<y>\n");
        }
    } else {
        printf(" Could not find client for fd %d\n", client_fd);
        send_to_client(client_fd, "SERVER: Internal error - client not found\n");
    }
}

// Signal handler for graceful shutdown
void cleanup_server(int sig) {
    printf("\n Received signal %d, shutting down server...\n", sig);
    
    // Clean up all clients
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            free_graph(&clients[i].graph);
            close(clients[i].fd);
        }
    }
    
    // Close listener
    if (listener_fd > 0) {
        close(listener_fd);
    }
    
    // Stop reactor
    if (global_reactor) {
        stopReactor(global_reactor);
    }
    
    printf("✅ Server shutdown complete\n");
    exit(0);
}

int main(void) {
    printf(" Starting Graph Server with Reactor Pattern\n");
    printf("==============================================\n");
    
    // Initialize client array
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = 0;
        clients[i].active = 0;
    }
    
    // Set up signal handling
    signal(SIGINT, cleanup_server);   // Ctrl+C
    signal(SIGTERM, cleanup_server);  // Termination
    
    // Create and configure listener socket
    listener_fd = get_listener_socket();
    if (listener_fd == -1) {
        fprintf(stderr, " Failed to create listener socket\n");
        exit(1);
    }
    
    printf(" Server listening on port %s\n", PORT);
    
    // Create reactor
    global_reactor = startReactor();
    if (!global_reactor) {
        fprintf(stderr, " Failed to create reactor\n");
        close(listener_fd);
        exit(1);
    }
    
    // Add listener to reactor
    printf("📡 Adding listener to reactor...\n");
    addFdToReactor(global_reactor, listener_fd, handle_listener_activity);
    
    printf("Server is ready and running with reactor pattern!\n");
    printf("Commands supported: Newgraph, CH, Newpoint, Removepoint\n");
    printf("Press Ctrl+C to stop the server\n\n");
    
    // Start the reactor loop - this will block and handle all events
    runReactor(global_reactor);
    
    // Clean up (should not reach here normally)
    cleanup_server(0);
    
    return 0;
}