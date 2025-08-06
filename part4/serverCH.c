#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <math.h>
#include <pthread.h> // <-- חדש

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
} Client;

Client clients[MAX_CLIENTS];
struct pollfd pfds[MAX_CLIENTS + 1];
int fd_count = 0;
int listener;

Graph shared_graph;                  // <-- גרף משותף
pthread_mutex_t graph_mutex = PTHREAD_MUTEX_INITIALIZER; // <-- mutex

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

void add_to_pfds(struct pollfd *pfds[], int newfd, int *fd_count, int *fd_size) {
    if (*fd_count == *fd_size) {
        *fd_size *= 2;
        *pfds = realloc(*pfds, sizeof(**pfds) * (*fd_size));
    }
    (*pfds)[*fd_count].fd = newfd;
    (*pfds)[*fd_count].events = POLLIN;
    (*fd_count)++;
}

void del_from_pfds(struct pollfd pfds[], int i, int *fd_count) {
    pfds[i] = pfds[*fd_count-1];
    (*fd_count)--;
}

Client* find_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd) return &clients[i];
    }
    return NULL;
}

void add_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == 0) {
            clients[i].fd = fd;
            break;
        }
    }
}

void remove_client(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd) {
            clients[i].fd = 0;
            break;
        }
    }
}

void send_to_client(int fd, const char *msg) {
    send(fd, msg, strlen(msg), 0);
}

int process_graph_command(Client* client, const char* msg) {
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
        send_to_client(client->fd, response);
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
            send_to_client(client->fd, response);
            return 1;
        }
    }
    if (strcmp(msg, "CH") == 0) {
        double area = convex_hull_area(&shared_graph);
        snprintf(response, sizeof(response), "SERVER: Convex Hull Area: %.6f\n", area);
        pthread_mutex_unlock(&graph_mutex);
        send_to_client(client->fd, response);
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
        send_to_client(client->fd, response);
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
        send_to_client(client->fd, response);
        return 1;
    }
    pthread_mutex_unlock(&graph_mutex);
    return 0;
}

int main(void) {
    int newfd;
    struct sockaddr_storage remoteaddr;
    socklen_t addrlen;
    char buf[256];
    char remoteIP[INET6_ADDRSTRLEN];
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = 0;
    int fd_size = 5;
    struct pollfd *pfds = malloc(sizeof *pfds * fd_size);
    listener = get_listener_socket();
    if (listener == -1) exit(1);
    pfds[0].fd = listener;
    pfds[0].events = POLLIN;
    fd_count = 1;
    init_graph(&shared_graph);
    printf("ChatServer with Convex Hull support running on port %s\n", PORT);
    for(;;) {
        int poll_count = poll(pfds, fd_count, -1);
        if (poll_count == -1) { perror("poll"); exit(1); }
        for(int i = 0; i < fd_count; i++) {
            if (pfds[i].revents & POLLIN) {
                if (pfds[i].fd == listener) {
                    addrlen = sizeof remoteaddr;
                    newfd = accept(listener, (struct sockaddr *)&remoteaddr, &addrlen);
                    if (newfd == -1) perror("accept");
                    else {
                        add_to_pfds(&pfds, newfd, &fd_count, &fd_size);
                        add_client(newfd);
                        printf("New connection from %s on socket %d\n",
                               inet_ntop(remoteaddr.ss_family,
                               get_in_addr((struct sockaddr*)&remoteaddr),
                               remoteIP, INET6_ADDRSTRLEN), newfd);
                    }
                } else {
                    int nbytes = recv(pfds[i].fd, buf, sizeof buf, 0);
                    int sender_fd = pfds[i].fd;
                    if (nbytes <= 0) {
                        if (nbytes == 0) printf("Socket %d hung up\n", sender_fd);
                        else perror("recv");
                        close(pfds[i].fd);
                        remove_client(sender_fd);
                        del_from_pfds(pfds, i, &fd_count);
                    } else {
                        buf[nbytes] = '\0';
                        char *newline = strchr(buf, '\n'); if (newline) *newline = '\0';
                        newline = strchr(buf, '\r'); if (newline) *newline = '\0';
                        Client* client = find_client(sender_fd);
                        if (!process_graph_command(client, buf)) {
                            send_to_client(sender_fd, "SERVER: Unknown command\n");
                        }
                    }
                }
            }
        }
    }
    return 0;
}