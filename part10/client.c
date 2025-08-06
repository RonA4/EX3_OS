#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <netdb.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <poll.h>
#include <arpa/inet.h>

#define PORT "9034"
#define MAXDATASIZE 1024

void *get_in_addr(struct sockaddr *sa) {
    return (sa->sa_family == AF_INET) ? (void*)&(((struct sockaddr_in*)sa)->sin_addr)
                                      : (void*)&(((struct sockaddr_in6*)sa)->sin6_addr);
}

void print_help() {
    printf("\n=== Graph Client with Convex Hull Support ===\n");
    printf("Graph commands:\n");
    printf("  Newgraph <n>        - Initialize graph for n points\n");
    printf("  <x> <y>             - Add point (after Newgraph)\n");
    printf("  CH                  - Calculate convex hull area\n");
    printf("  Newpoint <x>,<y>    - Add new point\n");
    printf("  Removepoint <x>,<y> - Remove point\n\n");
    printf("Other commands:\n");
    printf("  help                - Show this help message\n");
    printf("  quit / exit         - Exit client\n");
    printf("=============================================\n\n");
}

void print_examples() {
    printf("=== Usage Examples ===\n");
    printf("1. Create a triangle:\n");
    printf("   >> Newgraph 3\n");
    printf("   >> 0 0\n");
    printf("   >> 3 0\n");
    printf("   >> 1.5 2.6\n");
    printf("   >> CH\n\n");
    printf("2. Add/remove points:\n");
    printf("   >> Newpoint 5,5\n");
    printf("   >> Removepoint 0,0\n");
    printf("   >> CH\n");
    printf("======================\n\n");
}

int main(int argc, char *argv[]) {
    int sockfd, numbytes;
    char buf[MAXDATASIZE];
    char input[MAXDATASIZE];
    struct addrinfo hints, *servinfo, *p;
    int rv;
    char s[INET6_ADDRSTRLEN];
    struct pollfd pfds[2];
    int poll_count;

    if (argc != 2) {
        fprintf(stderr,"Usage: %s hostname\n", argv[0]);
        fprintf(stderr,"Example: %s localhost\n", argv[0]);
        exit(1);
    }

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    printf("Connecting to %s:%s...\n", argv[1], PORT);

    if ((rv = getaddrinfo(argv[1], PORT, &hints, &servinfo)) != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(rv));
        return 1;
    }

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
        fprintf(stderr, "client: failed to connect to %s:%s\n", argv[1], PORT);
        return 2;
    }

    inet_ntop(p->ai_family, get_in_addr((struct sockaddr *)p->ai_addr), s, sizeof s);
    printf("client: successfully connected to %s\n", s);

    freeaddrinfo(servinfo);

    printf("\n Connected to multi-threaded graph server!\n");
    print_help();

    pfds[0].fd = STDIN_FILENO;
    pfds[0].events = POLLIN;
    pfds[1].fd = sockfd;
    pfds[1].events = POLLIN;

    printf("Type 'help' for commands or 'examples' for usage examples\n");
    printf(">> ");
    fflush(stdout);

    for (;;) {
        poll_count = poll(pfds, 2, -1);
        if (poll_count == -1) {
            perror("poll");
            exit(1);
        }

        if (pfds[0].revents & POLLIN) {
            if (fgets(input, sizeof input, stdin) == NULL) {
                printf("\nDisconnecting...\n");
                break;
            }

            input[strcspn(input, "\n")] = '\0';

            if (strcmp(input, "quit") == 0 || strcmp(input, "exit") == 0) {
                printf("Disconnecting...\n");
                break;
            }
            if (strcmp(input, "help") == 0) {
                print_help();
                printf(">> ");
                fflush(stdout);
                continue;
            }
            if (strcmp(input, "examples") == 0) {
                print_examples();
                printf(">> ");
                fflush(stdout);
                continue;
            }

            if (strlen(input) == 0) {
                printf(">> ");
                fflush(stdout);
                continue;
            }

            // שליחת הפקודה לשרת
            strcat(input, "\n");
            if (send(sockfd, input, strlen(input), 0) == -1) {
                perror("send");
                exit(1);
            }

            printf(">> ");
            fflush(stdout);
        }

        // הודעה מהשרת
        if (pfds[1].revents & POLLIN) {
            if ((numbytes = recv(sockfd, buf, MAXDATASIZE-1, 0)) == -1) {
                perror("recv");
                exit(1);
            }

            if (numbytes == 0) {
                printf("\n Server disconnected\n");
                break;
            }

            buf[numbytes] = '\0';
            printf("\r%s", buf);
            printf(">> ");
            fflush(stdout);
        }
    }

    close(sockfd);
    printf("Connection closed. Goodbye! 👋\n");
    return 0;
}