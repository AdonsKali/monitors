
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

#include <fcntl.h>
#include <signal.h>
#include <stdint.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>

#include <netinet/in.h>
#include <arpa/inet.h>

#define DEFAULT_PORT 8080
#define BUFFER_SIZE 1024
#define BACKLOG 16

static volatile sig_atomic_t was_sighup = 0;

static void sighup_handler(int signo)
{
    (void)signo;
    was_sighup = 1;
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags == -1)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void close_client(int *client_fd)
{
    if (*client_fd != -1) {
        close(*client_fd);
        *client_fd = -1;
        printf("[SERVER] Client disconnected\n");
        fflush(stdout);
    }
}

int main(int argc, char *argv[])
{
    int server_fd = -1;
    int client_fd = -1;
    int exit_code = EXIT_FAILURE;
    int mask_installed = 0;

    int port = DEFAULT_PORT;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [port]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (argc == 2) {
        char *end = NULL;
        errno = 0;
        long value = strtol(argv[1], &end, 10);

        if (errno != 0 || end == argv[1] ||
            *end != '\0' || value < 1 || value > 65535) {
            fprintf(stderr, "Invalid port\n");
            return EXIT_FAILURE;
        }

        port = (int)value;
    }

    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("socket");
        goto cleanup;
    }

    int reuse = 1;

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) == -1) {
        perror("setsockopt");
        goto cleanup;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((uint16_t)port);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }

    if (listen(server_fd, BACKLOG) == -1) {
        perror("listen");
        goto cleanup;
    }

    if (server_fd >= FD_SETSIZE) {
        fprintf(stderr, "Server socket exceeds FD_SETSIZE\n");
        goto cleanup;
    }

    if (set_nonblocking(server_fd) == -1) {
        perror("fcntl server");
        goto cleanup;
    }

    sigset_t blocked_mask;
    sigset_t original_mask;
    sigset_t wait_mask;

    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);

    if (sigprocmask(SIG_BLOCK, &blocked_mask,
                    &original_mask) == -1) {
        perror("sigprocmask");
        goto cleanup;
    }

    mask_installed = 1;

    struct sigaction action;
    memset(&action, 0, sizeof(action));

    action.sa_handler = sighup_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        goto cleanup;
    }

    wait_mask = original_mask;
    sigdelset(&wait_mask, SIGHUP);

    printf("[SERVER] Started on port %d\n", port);
    printf("[SERVER] Waiting for connections...\n");
    fflush(stdout);

    exit_code = EXIT_SUCCESS;

    while (1) {

        fd_set read_fds;
        FD_ZERO(&read_fds);

        FD_SET(server_fd, &read_fds);

        int max_fd = server_fd;

        if (client_fd != -1) {
            FD_SET(client_fd, &read_fds);

            if (client_fd > max_fd)
                max_fd = client_fd;
        }

        int ready = pselect(
            max_fd + 1,
            &read_fds,
            NULL,
            NULL,
            NULL,
            &wait_mask
        );

        int select_errno = errno;

        if (was_sighup) {
            was_sighup = 0;

            printf("\n[SERVER] Received SIGHUP signal\n");
            fflush(stdout);
        }

        if (ready == -1) {
            if (select_errno == EINTR)
                continue;

            errno = select_errno;
            perror("pselect");
            exit_code = EXIT_FAILURE;
            break;
        }

        if (FD_ISSET(server_fd, &read_fds)) {

            while (1) {

                struct sockaddr_in client_address;
                socklen_t address_len = sizeof(client_address);

                int new_fd = accept(
                    server_fd,
                    (struct sockaddr *)&client_address,
                    &address_len
                );

                if (new_fd == -1) {
                    if (errno == EINTR)
                        continue;

                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                        break;

                    perror("accept");
                    break;
                }

                char ip[INET_ADDRSTRLEN];

                if (inet_ntop(AF_INET, &client_address.sin_addr,
                              ip, sizeof(ip)) == NULL) {
                    strcpy(ip, "unknown");
                }

                printf("[SERVER] New connection: %s:%u\n",
                       ip, (unsigned)ntohs(client_address.sin_port));
                fflush(stdout);

                if (client_fd == -1) {

                    if (new_fd >= FD_SETSIZE) {
                        printf("[SERVER] Descriptor too large, "
                               "connection rejected\n");
                        close(new_fd);
                        continue;
                    }

                    if (set_nonblocking(new_fd) == -1) {
                        perror("fcntl client");
                        close(new_fd);
                        continue;
                    }

                    client_fd = new_fd;

                    printf("[SERVER] Client accepted\n");
                    fflush(stdout);

                } else {

                    printf("[SERVER] Connection rejected\n");
                    fflush(stdout);

                    close(new_fd);
                }
            }
        }

        if (client_fd != -1 &&
            FD_ISSET(client_fd, &read_fds)) {

            char buffer[BUFFER_SIZE];

            ssize_t received = recv(
                client_fd,
                buffer,
                sizeof(buffer),
                0
            );

            if (received > 0) {

                printf("[SERVER] Received %zd bytes\n", received);
                fflush(stdout);

            } else if (received == 0) {

                close_client(&client_fd);

            } else {

                if (errno != EAGAIN &&
                    errno != EWOULDBLOCK &&
                    errno != EINTR) {

                    perror("recv");
                    close_client(&client_fd);
                }
            }
        }
    }

cleanup:

    if (client_fd != -1)
        close(client_fd);

    if (server_fd != -1)
        close(server_fd);

    if (mask_installed) {
        if (sigprocmask(SIG_SETMASK, &original_mask, NULL) == -1) {
            perror("sigprocmask restore");
            exit_code = EXIT_FAILURE;
        }
    }

    printf("[SERVER] Shutdown\n");

    return exit_code;
}