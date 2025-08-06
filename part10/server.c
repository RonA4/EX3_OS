#include "../part8/proactor.h"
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
#include <signal.h>

#define PORT "9034"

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

// Global variables
Graph shared_graph;
pthread_mutex_t graph_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_t proactor_thread;
pthread_t stdout_thread;
volatile int server_running = 1;

// For stdout thread communication
double last_area = 0.0;
int has_new_area = 0;
pthread_mutex_t stdout_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t stdout_cond = PTHREAD_COND_INITIALIZER;

// Graph functions (same as before)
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

// stdout thread function - מטפל בהדפסה ל-stdout
void* stdout_thread_func(void* arg) {
    printf("stdout thread started\n");
    
    while (server_running) {
        pthread_mutex_lock(&stdout_mutex);
        
        // חכה עד שיש area חדש
        while (!has_new_area && server_running) {
            pthread_cond_wait(&stdout_cond, &stdout_mutex);
        }
        
        if (!server_running) {
            pthread_mutex_unlock(&stdout_mutex);
            break;
        }
        
        double area = last_area;
        has_new_area = 0; // איפוס הדגל
        
        pthread_mutex_unlock(&stdout_mutex);
        
        // הדפסה ל-stdout בהתאם לthreshold
        if (area >= 100.0) {
            printf("At least 100 units belongs to CH\n");
            fflush(stdout);
        } else {
            printf("At least 100 units no longer belongs to CH\n");
            fflush(stdout);
        }
    }
    
    printf("stdout thread stopped\n");
    return NULL;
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
        
        // מעיר את ה-stdout thread עם ה-area החדש
        pthread_mutex_lock(&stdout_mutex);
        last_area = area;
        has_new_area = 1;
        pthread_cond_signal(&stdout_cond); // מעיר את stdout thread
        pthread_mutex_unlock(&stdout_mutex);
        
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

void* handle_client(void* arg) {
    int client_fd = *((int*)arg);
    free(arg);
    
    char buf[256];
    printf("Client handler started for socket %d\n", client_fd);
    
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
    printf("Client handler finished for socket %d\n", client_fd);
    
    return NULL;
}

void signal_handler(int sig) {
    printf("\nShutting down server...\n");
    server_running = 0;
    
    // מעיר את stdout thread לעצירה
    pthread_mutex_lock(&stdout_mutex);
    pthread_cond_signal(&stdout_cond);
    pthread_mutex_unlock(&stdout_mutex);
    
    if (proactor_thread) {
        stopProactor(proactor_thread);
    }
}

int main(void) {
    int listener;
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    listener = get_listener_socket();
    if (listener == -1) {
        fprintf(stderr, "Failed to create listener socket\n");
        exit(1);
    }
    
    init_graph(&shared_graph);
    
    // יצירת stdout thread
    if (pthread_create(&stdout_thread, NULL, stdout_thread_func, NULL) != 0) {
        perror("Failed to create stdout thread");
        exit(1);
    }
    
    printf("Server with stdout thread running on port %s\n", PORT);
    printf("Press Ctrl+C to stop\n");
    
    // התחלת proactor
    proactor_thread = startProactor(listener, handle_client);
    if (proactor_thread == (pthread_t){0}) {
        fprintf(stderr, "Failed to start proactor\n");
        close(listener);
        free_graph(&shared_graph);
        exit(1);
    }
    
    // המתנה
    while (server_running) {
        sleep(1);
    }
    
    printf("Stopping proactor...\n");
    stopProactor(proactor_thread);
    
    printf("Waiting for stdout thread...\n");
    pthread_join(stdout_thread, NULL);
    
    close(listener);
    free_graph(&shared_graph);
    pthread_mutex_destroy(&graph_mutex);
    pthread_mutex_destroy(&stdout_mutex);
    pthread_cond_destroy(&stdout_cond);
    
    printf("Server stopped cleanly.\n");
    return 0;
}