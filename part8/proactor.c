#include "proactor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>

typedef struct {
    int listener_fd;
    proactorFunc handler;
    volatile int* stop_flag;
} ProactorData;

#define MAX_PROACTORS 100
static struct {
    pthread_t thread;
    volatile int stop_flag;
    int active;
    int listener_fd;
} proactors[MAX_PROACTORS];

static pthread_mutex_t proactors_mutex = PTHREAD_MUTEX_INITIALIZER;

void* proactor_main(void* arg) {
    ProactorData* data = (ProactorData*)arg;
    int listener_fd = data->listener_fd;
    proactorFunc handler = data->handler;
    volatile int* stop_flag = data->stop_flag;
    free(data);

    signal(SIGPIPE, SIG_IGN);

    while (!(*stop_flag)) {
        struct sockaddr_storage client_addr;
        socklen_t addr_len = sizeof(client_addr);

        int client_fd = accept(listener_fd, (struct sockaddr*)&client_addr, &addr_len);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            if (*stop_flag) break;
            perror("accept");
            continue;
        }

        int* fd_ptr = malloc(sizeof(int));
        if (!fd_ptr) {
            perror("malloc");
            close(client_fd);
            continue;
        }
        *fd_ptr = client_fd;

        pthread_t client_thread;
        if (pthread_create(&client_thread, NULL, handler, fd_ptr) != 0) {
            perror("pthread_create");
            close(client_fd);
            free(fd_ptr);
            continue;
        }

        pthread_detach(client_thread);
    }

    return NULL;
}

pthread_t startProactor(int listener_fd, proactorFunc threadFunc) {
    pthread_t tid;

    pthread_mutex_lock(&proactors_mutex);
    int slot = -1;
    for (int i = 0; i < MAX_PROACTORS; ++i) {
        if (!proactors[i].active) {
            slot = i;
            proactors[i].active = 1;
            proactors[i].stop_flag = 0;
            proactors[i].listener_fd = listener_fd;
            break;
        }
    }
    pthread_mutex_unlock(&proactors_mutex);

    if (slot == -1) {
        fprintf(stderr, "Too many active proactors\n");
        return (pthread_t){0};
    }

    ProactorData* data = malloc(sizeof(ProactorData));
    if (!data) {
        perror("malloc");
        pthread_mutex_lock(&proactors_mutex);
        proactors[slot].active = 0;
        pthread_mutex_unlock(&proactors_mutex);
        return (pthread_t){0};
    }

    data->listener_fd = listener_fd;
    data->handler = threadFunc;
    data->stop_flag = &proactors[slot].stop_flag;

    if (pthread_create(&tid, NULL, proactor_main, data) != 0) {
        perror("pthread_create");
        free(data);
        pthread_mutex_lock(&proactors_mutex);
        proactors[slot].active = 0;
        pthread_mutex_unlock(&proactors_mutex);
        return (pthread_t){0};
    }

    pthread_mutex_lock(&proactors_mutex);
    proactors[slot].thread = tid;
    pthread_mutex_unlock(&proactors_mutex);

    return tid;
}

int stopProactor(pthread_t tid) {
    pthread_mutex_lock(&proactors_mutex);
    int slot = -1;
    for (int i = 0; i < MAX_PROACTORS; ++i) {
        if (proactors[i].active && pthread_equal(proactors[i].thread, tid)) {
            slot = i;
            proactors[i].stop_flag = 1;
            break;
        }
    }
    pthread_mutex_unlock(&proactors_mutex);

    if (slot == -1) {
        fprintf(stderr, "Proactor thread not found\n");
        return -1;
    }

    shutdown(proactors[slot].listener_fd, SHUT_RD);

    if (pthread_join(tid, NULL) != 0) {
        perror("pthread_join");
        return -1;
    }

    pthread_mutex_lock(&proactors_mutex);
    proactors[slot].active = 0;
    pthread_mutex_unlock(&proactors_mutex);

    return 0;
}