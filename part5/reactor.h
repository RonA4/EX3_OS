#ifndef REACTOR_H
#define REACTOR_H

/**
 * Reactor Pattern Implementation - Step 5
 * This header defines the interface for the reactor pattern library.
 */

// Function pointer type for reactor callbacks
// Takes a file descriptor and returns void
typedef void (*reactorFunc)(int fd);

/**
 * Starts a new reactor and returns a pointer to it
 * @return Pointer to the newly created reactor, NULL on failure
 */
void* startReactor();

/**
 * Adds a file descriptor to the reactor for reading
 * When the fd becomes ready for reading, the provided function will be called
 * 
 * @param reactor Pointer to the reactor
 * @param fd File descriptor to monitor
 * @param func Callback function to call when fd is ready
 * @return 0 on success, -1 on failure
 */
int addFdToReactor(void* reactor, int fd, reactorFunc func);

/**
 * Removes a file descriptor from the reactor
 * The fd will no longer be monitored
 * 
 * @param reactor Pointer to the reactor
 * @param fd File descriptor to remove
 * @return 0 on success, -1 on failure
 */
int removeFdFromReactor(void* reactor, int fd);

/**
 * Stops the reactor
 * This will cause the reactor loop to exit and free all resources
 * 
 * @param reactor Pointer to the reactor
 * @return 0 on success, -1 on failure
 */
int stopReactor(void* reactor);

/**
 * Helper function to run the reactor loop
 * This function starts the event loop and blocks until the reactor is stopped
 * 
 * @param reactor Pointer to the reactor
 */
void runReactor(void* reactor);

#endif // REACTOR_H