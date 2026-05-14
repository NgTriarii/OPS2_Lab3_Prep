#include "l7-common.h"

#define MAX_DOWNSTREAM_CLIENTS 100
#define MESSAGE_BUFFER_SIZE 512

void print_usage_and_exit(char *program_name) {
    fprintf(stderr, "Usage: %s <upstream_ip> <upstream_port> <local_listen_port>\n", program_name);
    exit(EXIT_FAILURE);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        print_usage_and_exit(argv[0]);
    }

    sethandler(SIG_IGN, SIGPIPE);

    int downstream_clients[MAX_DOWNSTREAM_CLIENTS];
    for (int i = 0; i < MAX_DOWNSTREAM_CLIENTS; i++) {
        downstream_clients[i] = -1;
    }

    int upstream_socket = connect_tcp_socket(argv[1], argv[2]);
    uint16_t listen_port = (uint16_t)atoi(argv[3]);
    int listen_socket = bind_tcp_socket(listen_port, 10);

    int socket_flags = fcntl(listen_socket, F_GETFL) | O_NONBLOCK;
    fcntl(listen_socket, F_SETFL, socket_flags);

    int epoll_descriptor = epoll_create1(0);
    if (epoll_descriptor < 0) {
        ERR("epoll_create1");
    }

    struct epoll_event event_config;
    struct epoll_event triggered_events[MAX_DOWNSTREAM_CLIENTS + 2];

    event_config.events = EPOLLIN;
    event_config.data.fd = listen_socket;
    if (epoll_ctl(epoll_descriptor, EPOLL_CTL_ADD, listen_socket, &event_config) == -1) {
        ERR("epoll_ctl listen_socket");
    }

    event_config.events = EPOLLIN;
    event_config.data.fd = upstream_socket;
    if (epoll_ctl(epoll_descriptor, EPOLL_CTL_ADD, upstream_socket, &event_config) == -1) {
        ERR("epoll_ctl upstream_socket");
    }

    while (1) {
        int active_fds_count = epoll_wait(epoll_descriptor, triggered_events, MAX_DOWNSTREAM_CLIENTS + 2, -1);
        
        if (active_fds_count == -1) {
            if (errno == EINTR) continue;
            ERR("epoll_wait");
        }

        for (int i = 0; i < active_fds_count; i++) {
            int current_fd = triggered_events[i].data.fd;

            if (current_fd == listen_socket) {
                int new_client_socket = add_new_client(listen_socket);
                
                if (new_client_socket >= 0) {
                    for (int j = 0; j < MAX_DOWNSTREAM_CLIENTS; j++) {
                        if (downstream_clients[j] == -1) {
                            downstream_clients[j] = new_client_socket;
                            break;
                        }
                    }
                }
            } 
            else if (current_fd == upstream_socket) {
                char message_buffer[MESSAGE_BUFFER_SIZE];
                ssize_t received_bytes = read(upstream_socket, message_buffer, sizeof(message_buffer) - 1);

                if (received_bytes <= 0) {
                    close(upstream_socket);
                    close(listen_socket);
                    close(epoll_descriptor);
                    exit(EXIT_SUCCESS);
                }

                message_buffer[received_bytes] = '\0';

                if (strncmp(message_buffer, "disconnect", 10) == 0) {
                    close(upstream_socket);
                    close(listen_socket);
                    close(epoll_descriptor);
                    exit(EXIT_SUCCESS);
                }

                for (int j = 0; j < MAX_DOWNSTREAM_CLIENTS; j++) {
                    int target_client_socket = downstream_clients[j];
                    
                    if (target_client_socket != -1) {
                        if (bulk_write(target_client_socket, message_buffer, received_bytes) < 0) {
                            close(target_client_socket);
                            downstream_clients[j] = -1;
                        }
                    }
                }
            }
        }
    }

    return EXIT_SUCCESS;
}