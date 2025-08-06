#include "reactor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>
#include <errno.h>

#define MAX_FDS 1024

/**
 * Internal reactor structure
 * Hidden from the user - they only see void* pointers
 */
struct reactor {
    reactorFunc reactorFuncs[MAX_FDS];  // Array of callback functions
    fd_set master_fds;                  // Master set of file descriptors
    int max_fd;                         // Highest file descriptor number
    int running;                        // Is the reactor running
};

// Forward declaration of internal functions
static void reactorLoop(struct reactor* r);

/**
 * Starts a new reactor and returns a pointer to it
 */
void* startReactor() {
    // Allocate memory for the reactor
    struct reactor* r = (struct reactor*)malloc(sizeof(struct reactor));
    if (!r) {
        perror("Failed to allocate memory for reactor");
        return NULL;
    }
    
    // Initialize the reactor structure
    memset(r->reactorFuncs, 0, sizeof(r->reactorFuncs));
    FD_ZERO(&r->master_fds);
    r->max_fd = -1;
    r->running = 1;
    
    printf("Reactor started successfully\n");
    return r;
}

/**
 * Adds a file descriptor to the reactor for reading
 */
int addFdToReactor(void* reactor_ptr, int fd, reactorFunc func) {
    struct reactor* r = (struct reactor*)reactor_ptr;
    
    if (!r || fd < 0 || fd >= MAX_FDS) {
        return -1;  // Invalid input
    }
    
    // Add the file descriptor to the master set
    FD_SET(fd, &r->master_fds);
    
    // Store the callback function
    r->reactorFuncs[fd] = func;
    
    // Update max_fd if necessary
    if (fd > r->max_fd) {
        r->max_fd = fd;
    }
    
    printf("Added fd %d to reactor\n", fd);
    return 0;  // Success
}

/**
 * Removes a file descriptor from the reactor
 */
int removeFdFromReactor(void* reactor_ptr, int fd) {
    struct reactor* r = (struct reactor*)reactor_ptr;
    
    if (!r || fd < 0 || fd >= MAX_FDS) {
        return -1;  // Invalid input
    }
    
    // Remove the file descriptor from the master set
    FD_CLR(fd, &r->master_fds);
    
    // Clear the callback function
    r->reactorFuncs[fd] = NULL;
    
    // Update max_fd if necessary
    if (fd == r->max_fd) {
        // Find the new maximum fd
        r->max_fd = -1;
        for (int i = 0; i < MAX_FDS; i++) {
            if (FD_ISSET(i, &r->master_fds) && i > r->max_fd) {
                r->max_fd = i;
            }
        }
    }
    
    printf("Removed fd %d from reactor\n", fd);
    return 0;  // Success
}

/**
 * Stops the reactor
 */
int stopReactor(void* reactor_ptr) {
    struct reactor* r = (struct reactor*)reactor_ptr;
    
    if (!r) {
        return -1;  
    }
   
    r->running = 0;
    
    printf("Reactor stopped\n");
    
    FD_ZERO(&r->master_fds);
    memset(r->reactorFuncs, 0, sizeof(r->reactorFuncs));
    free(r);
    
    return 0;  
}


static void reactorLoop(struct reactor* r) {
    printf("Starting reactor loop...\n");
    
    for (;;) {
        if (!r->running) {
            printf("Reactor loop stopping...\n");
            break;
        }
        
    
        fd_set reactorfds;
        reactorfds = r->master_fds;  
        
        struct timeval tv;
        tv.tv_sec = 1;    
        tv.tv_usec = 0;    
        
    
        if (r->max_fd < 0) {
            usleep(100000);  
            continue;
        }
        

        int activity = select(r->max_fd + 1, &reactorfds, NULL, NULL, &tv);
        
        if (activity < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("select failed");
            break;
        } else if (activity == 0) {
            continue;
        }
    
        for (int i = 0; i <= r->max_fd; ++i) {
            if (FD_ISSET(i, &reactorfds)) {
                if (r->reactorFuncs[i] != NULL) {
                    r->reactorFuncs[i](i);
                }
            }
        }
    }
    
    printf("Reactor loop ended\n");
}

/**
 * Helper function to run the reactor loop
 * This can be called after setting up the reactor and adding file descriptors
 */
void runReactor(void* reactor_ptr) {
    struct reactor* r = (struct reactor*)reactor_ptr;
    if (r) {
        reactorLoop(r);
    }
}