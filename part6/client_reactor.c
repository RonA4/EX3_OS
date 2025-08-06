
#include "../part5/reactor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <netdb.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <signal.h>

#define PORT "9032"
#define MAXDATASIZE 1024

// Global variables
int server_sockfd = -1;
void* global_reactor = NULL;
int should_exit = 0;

void *get_in_addr(struct sockaddr *sa) {
    return (sa->sa_family == AF_INET) ? (void*)&(((struct sockaddr_in*)sa)->sin_addr)
                                      : (void*)&(((struct sockaddr_in6*)sa)->sin6_addr);
}

void print_help() {
    printf("\n=== Graph Client with Convex Hull Support (Reactor Version) ===\n");
    printf("Graph commands:\n");
    printf("  Newgraph <n>        - Initialize graph for n points\n");
    printf("  <x> <y>             - Add point (after Newgraph)\n");
    printf("  CH                  - Calculate convex hull area\n");
    printf("  Newpoint <x>,<y>    - Add new point\n");
    printf("  Removepoint <x>,<y> - Remove point\n");
    printf("  help                - Show this help\n");
    printf("  quit                - Exit client\n");
    printf("================================================================\n\n");
}

// Reactor callback for stdin (user input)
void handle_stdin_input(int fd) {
    char input[MAXDATASIZE];
    
    if (fgets(input, sizeof(input), stdin) == NULL) {
        printf("\n🔌 EOF received, disconnecting...\n");
        should_exit = 1;
        if (global_reactor) {
            stopReactor(global_reactor);
        }
        return;
    }
    
    // Remove newline
    input[strcspn(input, "\n")] = '\0';
    
    // Handle empty input
    if (strlen(input) == 0) {
        printf(">> ");
        fflush(stdout);
        return;
    }
    
    // Handle quit commands
    if (strcmp(input, "quit") == 0 || strcmp(input, "exit") == 0) {
        printf("🔌 Disconnecting...\n");
        should_exit = 1;
        if (global_reactor) {
            stopReactor(global_reactor);
        }
        return;
    }
    
    // Handle help command
    if (strcmp(input, "help") == 0) {
        print_help();
        printf(">> ");
        fflush(stdout);
        return;
    }
    
    // Send command to server
    printf(" Sending: '%s'\n", input);
    strcat(input, "\n");  // Add newline for server
    
    if (send(server_sockfd, input, strlen(input), 0) == -1) {
        perror("send");
        printf(" Failed to send command to server\n");
        should_exit = 1;
        if (global_reactor) {
            stopReactor(global_reactor);
        }
        return;
    }
    
    printf(">> ");
    fflush(stdout);
}

// Reactor callback for server socket (server responses)
void handle_server_response(int fd) {
    char buf[MAXDATASIZE];
    int numbytes;
    
    numbytes = recv(fd, buf, MAXDATASIZE-1, 0);
    
    if (numbytes <= 0) {
        if (numbytes == 0) {
            printf("\nServer disconnected\n");
        } else {
            perror("recv");
        }
        
        should_exit = 1;
        if (global_reactor) {
            stopReactor(global_reactor);
        }
        return;
    }
    
    buf[numbytes] = '\0';
    
    // Clear current prompt line and show server response
    printf("\r%s", buf);
    printf(">> ");
    fflush(stdout);
}

// Signal handler for graceful shutdown
void cleanup_client(int sig) {
    printf("\n Received signal %d, shutting down client...\n", sig);
    
    should_exit = 1;
    
    if (server_sockfd > 0) {
        close(server_sockfd);
    }
    
    if (global_reactor) {
        stopReactor(global_reactor);
    }
    
    printf("Client shutdown complete\n");
    exit(0);
}

int connect_to_server(const char* hostname) {
    int sockfd;
    struct addrinfo hints, *servinfo, *p;
    int rv;
    char s[INET6_ADDRSTRLEN];
    
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    
    if ((rv = getaddrinfo(hostname, PORT, &hints, &servinfo)) != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(rv));
        return -1;
    }
    
    // Try to connect to first available address
    for(p = servinfo; p != NULL; p = p->ai_next) {
        if ((sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            perror("client: socket");
            continue;
        }
        
        if (connect(sockfd, p->ai_addr, p->ai_addrlen) == -1) {
            close(sockfd);
            perror("client: connect");
            continue;
        }
        
        break;
    }
    
    if (p == NULL) {
        fprintf(stderr, " Failed to connect to server\n");
        freeaddrinfo(servinfo);
        return -1;
    }
    
    inet_ntop(p->ai_family, get_in_addr((struct sockaddr *)p->ai_addr), s, sizeof s);
    printf(" Connected to %s\n", s);
    
    freeaddrinfo(servinfo);
    return sockfd;
}

int main(int argc, char *argv[]) {
    printf("Starting Graph Client with Reactor Pattern\n");
    printf("==============================================\n");
    
    if (argc != 2) {
        fprintf(stderr, "Usage: %s hostname\n", argv[0]);
        fprintf(stderr, "Example: %s localhost\n", argv[0]);
        exit(1);
    }
    
    // Set up signal handling
    signal(SIGINT, cleanup_client);   // Ctrl+C
    signal(SIGTERM, cleanup_client);  // Termination
    
    // Connect to server
    printf("Connecting to server %s on port %s...\n", argv[1], PORT);
    server_sockfd = connect_to_server(argv[1]);
    if (server_sockfd == -1) {
        exit(1);
    }
    
    printf("Connected to graph server with Convex Hull support!\n");
    
    // Create reactor
    global_reactor = startReactor();
    if (!global_reactor) {
        fprintf(stderr, " Failed to create reactor\n");
        close(server_sockfd);
        exit(1);
    }
    
    // Add stdin and server socket to reactor
    printf("Setting up reactor for input handling...\n");
    addFdToReactor(global_reactor, STDIN_FILENO, handle_stdin_input);
    addFdToReactor(global_reactor, server_sockfd, handle_server_response);
    
    // Show help and prompt
    print_help();
    printf(" The client now uses reactor pattern for handling I/O!\n");
    printf(" Type commands below:\n");
    printf(">> ");
    fflush(stdout);
    
    // Start the reactor loop
    printf("Starting reactor loop...\n");
    runReactor(global_reactor);
    
    // Cleanup (reached after reactor stops)
    printf(" Cleaning up...\n");
    
    if (server_sockfd > 0) {
        close(server_sockfd);
    }
    
    printf(" Client terminated.\n");
    return 0;
}