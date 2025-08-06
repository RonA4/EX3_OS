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
#include <pthread.h>

#define PORT "9034"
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
    int thread_id;
    pthread_t thread;
} Client;

Client clients[MAX_CLIENTS];
int client_count = 0;
int listener;
Graph shared_graph;
pthread_mutex_t graph_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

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

void send_to_client(int fd, const char *msg) {
    send(fd, msg, strlen(msg), 0);
}

int process_graph_command(int client_fd, const char* msg) {
    char response[1024];
    
    pthread_mutex_lock(&graph_mutex);
    
    if (strncmp(msg, "Newgraph ", 9) == 0) {
        int n;
        if (sscanf(msg, "Newgraph %d", &n) == 1) {
            clear_graph(&shared_graph);
            shared_graph.expected_points = n;
            snprintf(response, sizeof(response), "SERVER: Graph initialized for %d points\n", n);
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Newgraph format\n");
        }
        pthread_mutex_unlock(&graph_mutex);
        send_to_client(client_fd, response);
        return 1;
    }
    
    if (shared_graph.expected_points > 0 && shared_graph.reading_points < shared_graph.expected_points) {
        double x, y;
        if (sscanf(msg, "%lf %lf", &x, &y) == 2) {
            add_point(&shared_graph, x, y);
            shared_graph.reading_points++;
            snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) added. %d/%d points\n",
                     x, y, shared_graph.reading_points, shared_graph.expected_points);
            pthread_mutex_unlock(&graph_mutex);
            send_to_client(client_fd, response);
            return 1;
        }
    }
    
    if (strcmp(msg, "CH") == 0) {
        double area = convex_hull_area(&shared_graph);
        snprintf(response, sizeof(response), "SERVER: Convex Hull Area: %.6f\n", area);
        pthread_mutex_unlock(&graph_mutex);
        send_to_client(client_fd, response);
        return 1;
    }
    
    if (strncmp(msg, "Newpoint ", 9) == 0) {
        double x, y;
        if (sscanf(msg, "Newpoint %lf,%lf", &x, &y) == 2) {
            add_point(&shared_graph, x, y);
            snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) added\n", x, y);
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Newpoint format\n");
        }
        pthread_mutex_unlock(&graph_mutex);
        send_to_client(client_fd, response);
        return 1;
    }
    
    if (strncmp(msg, "Removepoint ", 12) == 0) {
        double x, y;
        if (sscanf(msg, "Removepoint %lf,%lf", &x, &y) == 2) {
            int old_size = shared_graph.size;
            remove_point(&shared_graph, x, y);
            if (shared_graph.size < old_size) {
                snprintf(response, sizeof(response), "SERVER: Point (%.2f, %.2f) removed\n", x, y);
            } else {
                snprintf(response, sizeof(response), "SERVER: Error - Point (%.2f, %.2f) not found\n", x, y);
            }
        } else {
            snprintf(response, sizeof(response), "SERVER: Error - Invalid Removepoint format\n");
        }
        pthread_mutex_unlock(&graph_mutex);
        send_to_client(client_fd, response);
        return 1;
    }
    
    pthread_mutex_unlock(&graph_mutex);
    return 0;
}

void remove_client(int fd) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd) {
            clients[i].fd = 0;
            clients[i].thread_id = 0;
            client_count--;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

void* handle_client(void* arg) {
    int client_fd = *((int*)arg);
    free(arg); // שחרור הזיכרון שהוקצה ב-main
    
    char buf[256];
    printf("Thread started for client %d\n", client_fd);
    
    while (1) {
        int nbytes = recv(client_fd, buf, sizeof(buf) - 1, 0);
        
        if (nbytes <= 0) {
            if (nbytes == 0) {
                printf("Client %d disconnected\n", client_fd);
            } else {
                perror("recv");
            }
            break;
        }
        
        buf[nbytes] = '\0';
        
        // ניקוי תווי סוף שורה
        char *newline = strchr(buf, '\n'); 
        if (newline) *newline = '\0';
        newline = strchr(buf, '\r'); 
        if (newline) *newline = '\0';
        
        printf("Client %d: %s\n", client_fd, buf);
        
        if (!process_graph_command(client_fd, buf)) {
            send_to_client(client_fd, "SERVER: Unknown command\n");
        }
    }
    
    close(client_fd);
    remove_client(client_fd);
    printf("Thread for client %d terminated\n", client_fd);
    
    return NULL;
}

int add_client(int fd) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == 0) {
            clients[i].fd = fd;
            clients[i].thread_id = i;
            client_count++;
            pthread_mutex_unlock(&clients_mutex);
            return i;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
    return -1; 
}

int main(void) {
    struct sockaddr_storage remoteaddr;
    socklen_t addrlen;
    char remoteIP[INET6_ADDRSTRLEN];
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = 0;
        clients[i].thread_id = 0;
    }
    listener = get_listener_socket();
    if (listener == -1) {
        fprintf(stderr, "Failed to create listener socket\n");
        exit(1);
    }
    
    
    init_graph(&shared_graph);
    
    printf("Multi-threaded ChatServer with Convex Hull support running on port %s\n", PORT);
    printf("Maximum clients: %d\n", MAX_CLIENTS);
    
   
    while (1) {
        addrlen = sizeof(remoteaddr);
        int newfd = accept(listener, (struct sockaddr *)&remoteaddr, &addrlen);
        
        if (newfd == -1) {
            perror("accept");
            continue;
        }
        
        int client_index = add_client(newfd);
        if (client_index == -1) {
            printf("Maximum clients reached, rejecting connection\n");
            send(newfd, "SERVER: Maximum clients reached\n", 32, 0);
            close(newfd);
            continue;
        }
        
        printf("New connection from %s on socket %d (client #%d)\n",
               inet_ntop(remoteaddr.ss_family,
                        get_in_addr((struct sockaddr*)&remoteaddr),
                        remoteIP, INET6_ADDRSTRLEN), 
               newfd, client_index);
        
        int* client_fd_ptr = malloc(sizeof(int));
        *client_fd_ptr = newfd;
        
        if (pthread_create(&clients[client_index].thread, NULL, handle_client, client_fd_ptr) != 0) {
            perror("pthread_create");
            close(newfd);
            remove_client(newfd);
            free(client_fd_ptr);
            continue;
        }
        
        
        pthread_detach(clients[client_index].thread);
        
        printf("Thread created for client %d\n", newfd);
    }
    
   
    close(listener);
    free_graph(&shared_graph);
    pthread_mutex_destroy(&graph_mutex);
    pthread_mutex_destroy(&clients_mutex);
    
    return 0;
}