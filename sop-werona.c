#include "l7-common.h"

void usage(char *name)
{
    printf("%s <timeout>\n", name);
    printf("  timeout - max waiting time after receiving the last message/connection (in seconds)\n");
    exit(EXIT_FAILURE);
}

#define SWAP(a, b)                      \
    do                                  \
    {                                   \
        __typeof__(a) __a = (a);        \
        __typeof__(b) __b = (b);        \
        __typeof__(*__a) __tmp = *__a;  \
        *__a = *__b;                    \
        *__b = __tmp;                   \
    } while (0)

#define MAX_CLIENTS 10
#define MAX_PAIRS 3
#define UNIX_SK_NAME "Laurenty"
#define MAX_MSG_LEN 63
#define BACKLOG 3


typedef struct client{
    int fd;
    char name[MAX_MSG_LEN+1];
    char name_of_beloved[MAX_MSG_LEN+1];
    char buff[MAX_MSG_LEN+1];
    int buff_size;
}client_t;

int find_free_client_index(client_t* clients){
    for(int i = 0; i < MAX_CLIENTS; i++){
        if(clients[i].fd == -1){
            return i;
        }
    }
    return -1;
}

int find_client_index(client_t* clients, int fd){
    for(int i = 0; i < MAX_CLIENTS; i++){
        if(fd == clients[i].fd){
            return i;
        }
    }
    return -1;
}

void initialize_clients(client_t* clients){
    for(int i = 0; i < MAX_CLIENTS; i++){
        clients[i].fd = -1;
        clients[i].name[0] = '\0';
        clients[i].buff[0] = '\0';
        clients[i].name_of_beloved[0] = '\0';
        clients[i].buff_size = 0;
    }
}

void delete_client(client_t* clients, int fd){
    for(int i = 0; i < MAX_CLIENTS; i++){
        if(fd == clients[i].fd){
            clients[i].fd = -1;
            clients[i].name[0] = '\0';
            clients[i].buff[0] = '\0';
            clients[i].name_of_beloved[0] = '\0';
            clients[i].buff_size = 0;
            close(fd);
            return;
        }
    }

}

void delete_all_client(client_t* clients){
    for(int i = 0; i < MAX_CLIENTS; i++){
        if(clients[i].fd != -1){
            close(clients[i].fd);
            clients[i].fd = -1;
            clients[i].name[0] = '\0';
            clients[i].buff[0] = '\0';
            clients[i].name_of_beloved[0] = '\0';
            clients[i].buff_size = 0;
        }
    }
}

int find_partner(client_t* clients, int curr_idx){
    for(int i = 0; i < MAX_CLIENTS; i++){
        if(strcmp(clients[curr_idx].name, clients[i].name_of_beloved) == 0){
            return i;
        }
    }
    return -1;
}

void doServer(int local_listen_socket, int timeout){
    
    int epoll_descriptor;
    if ((epoll_descriptor = epoll_create1(0)) < 0)
    {
        ERR("epoll_create:");
    }
    struct epoll_event event, events[MAX_CLIENTS];
    event.events = EPOLLIN;
    event.data.fd = local_listen_socket;
    if(epoll_ctl(epoll_descriptor, EPOLL_CTL_ADD, local_listen_socket, &event) == -1){
        ERR("epoll_ctl");
    }
    event.data.fd = STDIN_FILENO;
    if(epoll_ctl(epoll_descriptor, EPOLL_CTL_ADD, STDIN_FILENO, &event) == -1){
        ERR("epoll_ctl");
    }
    int new_flags = fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK;
    fcntl(STDIN_FILENO, F_SETFL, new_flags);
    int nfds;
    client_t clients[MAX_CLIENTS];
    initialize_clients(clients);
    while(1){
        if((nfds = epoll_wait(epoll_descriptor, events, MAX_CLIENTS, timeout*1000)) == -1){
            ERR("epoll_wait");
        }
        if(nfds == 0){
            // timeout closing the server
            printf("No one needs my help anymore!\n");
            close(epoll_descriptor);
            for(int i = 0; i < MAX_CLIENTS; i++){
                delete_all_client(clients);
            }
            return;
        }
        for(int i = 0; i < nfds; i++){
            int fd = events[i].data.fd;
            // fd is a file descriptor of currently handled event.
            if(fd == local_listen_socket){
                int new_client = add_new_client(fd);

                new_flags = fcntl(new_client, F_GETFL) | O_NONBLOCK;
                fcntl(new_client, F_SETFL, new_flags);
                
                printf("Another young person %d needs my help!\n", new_client);
                int client_idx = find_free_client_index(clients);
                if(client_idx == -1){
                    close(new_client);
                    continue;
                }
                clients[client_idx].fd = new_client;
                event.data.fd = new_client;
                if(epoll_ctl(epoll_descriptor, EPOLL_CTL_ADD, new_client, &event) == -1){
                    ERR("epoll_ctl");
                }
            }
            else if(fd == STDIN_FILENO){
                char stdin_buff[MAX_MSG_LEN];
                if(read(STDIN_FILENO, stdin_buff, MAX_MSG_LEN) == -1){
                    ERR("read");
                }
                char* newline_stdin, *collomn_stdin;
                if((newline_stdin = strchr(stdin_buff, '\n')) && (collomn_stdin = strchr(stdin_buff, ':'))){
                    *newline_stdin = '\0';
                    *collomn_stdin = '\0';
                    for(int j = 0; j < MAX_CLIENTS; j++){
                        if(strcmp(clients[j].name, stdin_buff) == 0){
                            if(write(clients[j].fd, collomn_stdin+1, strlen(collomn_stdin+1)) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                            if(write(clients[j].fd, "\n", 1) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                            break;
                        }
                    }
                    
                }
            }
            else{
                ssize_t bytes_read = 0;
                int client_idx = find_client_index(clients, fd);
                if(client_idx == -1){
                    continue;
                }
                // reading starting from buff_size, since buff might be not empty and we need to start from the buff_size.
                // reading up to the MAX_MSG_LEN
                if((bytes_read = read(fd, clients[client_idx].buff+clients[client_idx].buff_size, MAX_MSG_LEN-clients[client_idx].buff_size)) == -1){
                    ERR("read");
                }
                if(bytes_read == 0){
                    printf("I lost contact with %s\n", clients[client_idx].name);
                    delete_client(clients, fd);
                }
                clients[client_idx].buff_size += bytes_read;
                
                clients[client_idx].buff[clients[client_idx].buff_size] = '\0';
                char* new_line;
                printf("%s\n", clients[client_idx].buff);
                while((new_line = strchr(clients[client_idx].buff, '\n'))){
                    *new_line = '\0';
                    if(clients[client_idx].name[0] == '\0'){
                        strcpy(clients[client_idx].name, clients[client_idx].buff);
                    }
                    else if (clients[client_idx].name_of_beloved[0] == '\0')
                    {
                        strcpy(clients[client_idx].name_of_beloved, clients[client_idx].buff);
                        printf("%s wants to marry %s\n", clients[client_idx].name, clients[client_idx].name_of_beloved);
                        int found_partner = find_partner(clients, client_idx);
                        if(found_partner != -1){
                            printf("%s and %s got married!\n", clients[client_idx].name, clients[found_partner].name);
                            char congratulation_buff[MAX_MSG_LEN*3];
                            snprintf(congratulation_buff, sizeof(congratulation_buff), "Congratulations, %s and %s!\n", clients[client_idx].name, clients[found_partner].name);
                            // there is the problem when name is \n, we wont fix it.
                            
                            if(write(clients[found_partner].fd, congratulation_buff, strlen(congratulation_buff)) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                            if(write(clients[client_idx].fd, congratulation_buff, strlen(congratulation_buff)) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                            
                        }
                        
                    }

                    else{
                        char char_message[MAX_MSG_LEN];
                        strcpy(char_message, clients[client_idx].buff);
                        int found_partner = find_partner(clients, client_idx);
                        if(found_partner != -1){
                            if(write(clients[found_partner].fd, char_message, strlen(char_message)) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                            if(write(clients[found_partner].fd, "\n", 1) == -1){
                                if(errno == EPIPE){continue;}
                                ERR("write");
                            }
                        }
                    }
                    clients[client_idx].buff_size -= strlen(clients[client_idx].buff)+1;
                    memmove(clients[client_idx].buff, new_line+1, MAX_MSG_LEN-(new_line - clients[client_idx].buff));
                }
            }
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        usage(argv[0]);
        exit(EXIT_FAILURE);
    }

    int timeout = atoi(argv[1]);
    if (timeout < 1)
    {
        usage(argv[0]);
        exit(EXIT_FAILURE);
    }

    sethandler(SIG_IGN, SIGPIPE);
    

    int local_listen_socket, new_flags;
    local_listen_socket = bind_local_socket(UNIX_SK_NAME, BACKLOG);
    new_flags = fcntl(local_listen_socket, F_GETFL) | O_NONBLOCK;
    fcntl(local_listen_socket, F_SETFL, new_flags);

    doServer(local_listen_socket, timeout);

    close(local_listen_socket);
    unlink(UNIX_SK_NAME);
    return EXIT_SUCCESS;
}