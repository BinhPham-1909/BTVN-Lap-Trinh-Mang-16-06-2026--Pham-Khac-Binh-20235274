#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>

#define MAX_CLIENTS 256
#define PORT 8080

typedef struct {
    int fd;
    char nick[64];
    int is_op;
} Client;

// Hàm gửi chuỗi phản hồi trực tiếp
void send_str(int fd, const char *str) {
    send(fd, str, strlen(str), 0);
}

// Hàm phát sóng cho tất cả (loại trừ người gửi)
void broadcast(struct pollfd *fds, Client *clients, int nfds, const char *msg, int exclude_fd) {
    for (int i = 1; i < nfds; i++) {
        if (fds[i].fd != -1 && fds[i].fd != exclude_fd && strlen(clients[i].nick) > 0) {
            send_str(fds[i].fd, msg);
        }
    }
}

int main() {
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    bind(listener, (struct sockaddr*)&addr, sizeof(addr));
    listen(listener, 128);
    
    printf("[*] Chat Server dang chay tren port %d...\n", PORT);

    struct pollfd fds[MAX_CLIENTS];
    Client clients[MAX_CLIENTS];
    int nfds = 1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        clients[i].fd = -1;
        memset(clients[i].nick, 0, 64);
        clients[i].is_op = 0;
    }
    
    fds[0].fd = listener;
    fds[0].events = POLLIN;

    while (1) {
        int ret = poll(fds, nfds, -1);
        if (ret < 0) break;

        // 1. KẾT NỐI MỚI 
        if (fds[0].revents & POLLIN) {
            int client_sock = accept(listener, NULL, NULL);
            if (nfds < MAX_CLIENTS) {
                fds[nfds].fd = client_sock;
                fds[nfds].events = POLLIN;
                clients[nfds].fd = client_sock;
                memset(clients[nfds].nick, 0, 64);
                clients[nfds].is_op = 0;
                nfds++;
            } else {
                close(client_sock);
            }
        }

        // 2. XỬ LÝ LỆNH TỪ CLIENT
        for (int i = 1; i < nfds; i++) {
            if (fds[i].revents & POLLIN) {
                char buf[2048];
                int bytes = recv(fds[i].fd, buf, sizeof(buf) - 1, 0);

                //  XỬ LÝ MẤT KẾT NỐI ĐỘT NGỘT 
                if (bytes <= 0) {
                    if (strlen(clients[i].nick) > 0) {
                        char out[256];
                        sprintf(out, "QUIT %s\n", clients[i].nick);
                        broadcast(fds, clients, nfds, out, fds[i].fd);
                    }
                    close(fds[i].fd);
                    fds[i].fd = -1;
                    clients[i].nick[0] = '\0';
                    clients[i].is_op = 0;
                } 
                //  XỬ LÝ LỆNH 
                else {
                    buf[bytes] = '\0';
                    char *cmd = strtok(buf, "\n");
                    while (cmd != NULL) {
                        int len = strlen(cmd);
                        if (len > 0 && cmd[len-1] == '\r') cmd[len-1] = '\0';
                        if (strlen(cmd) == 0) { cmd = strtok(NULL, "\n"); continue; }

                        Client *me = &clients[i];
                        char out[2048];

                        // ================= LỆNH JOIN =================
                        if (strncmp(cmd, "JOIN ", 5) == 0) {
                            char *nick = cmd + 5;
                            
                            // Kiểm tra nickname 
                            int valid = 1;
                            for (int k = 0; k < strlen(nick); k++) {
                                if (!(nick[k] >= 'a' && nick[k] <= 'z') && 
                                    !(nick[k] >= '0' && nick[k] <= '9') && 
                                    nick[k] != '_') {
                                    valid = 0;
                                    break;
                                }
                            }

                            if (strlen(nick) == 0 || !valid) {
                                send_str(me->fd, "201 INVALID NICK NAME\n");
                            } else {
                                int dup = 0;
                                for (int j = 1; j < nfds; j++) 
                                    if (fds[j].fd != -1 && strcmp(clients[j].nick, nick) == 0) dup = 1;
                                
                                if (dup) {
                                    send_str(me->fd, "200 NICKNAME IN USE\n");
                                } else {
                                    strcpy(me->nick, nick);
                                    
                                    // Cấp quyền OP nếu phòng chưa có ai
                                    int has_op = 0;
                                    for (int j = 1; j < nfds; j++) 
                                        if (fds[j].fd != -1 && j != i && clients[j].is_op) has_op = 1;
                                    if (!has_op) me->is_op = 1;

                                    send_str(me->fd, "100 OK\n");
                                    sprintf(out, "JOIN %s\n", me->nick);
                                    broadcast(fds, clients, nfds, out, me->fd);
                                }
                            }
                        }
                        // ================= LỆNH MSG =================
                        else if (strncmp(cmd, "MSG ", 4) == 0) {
                            send_str(me->fd, "100 OK\n");
                            sprintf(out, "MSG %s %s\n", me->nick, cmd + 4);
                            broadcast(fds, clients, nfds, out, me->fd);
                        }
                        // ================= LỆNH PMSG =================
                        else if (strncmp(cmd, "PMSG ", 5) == 0) {
                            char *target = cmd + 5;
                            char *msg = strchr(target, ' ');
                            if (msg != NULL) {
                                *msg = '\0'; msg++; 
                                int target_fd = -1;
                                for (int j = 1; j < nfds; j++) 
                                    if (fds[j].fd != -1 && strcmp(clients[j].nick, target) == 0) target_fd = fds[j].fd;
                                
                                if (target_fd != -1) {
                                    send_str(me->fd, "100 OK\n");
                                    sprintf(out, "PMSG %s %s\n", me->nick, msg);
                                    send_str(target_fd, out);
                                } else send_str(me->fd, "202 UNKNOWN NICKNAME\n");
                            }
                        }
                        // ================= LỆNH OP =================
                        else if (strncmp(cmd, "OP ", 3) == 0) {
                            if (!me->is_op) send_str(me->fd, "203 DENIED\n");
                            else {
                                char *target = cmd + 3;
                                int target_idx = -1;
                                for (int j = 1; j < nfds; j++) 
                                    if (fds[j].fd != -1 && strcmp(clients[j].nick, target) == 0) target_idx = j;
                                
                                if (target_idx != -1) {
                                    me->is_op = 0; 
                                    clients[target_idx].is_op = 1; 
                                    send_str(me->fd, "100 OK\n");
                                    sprintf(out, "OP %s\n", target);
                                    broadcast(fds, clients, nfds, out, me->fd);
                                } else send_str(me->fd, "202 UNKNOWN NICKNAME\n");
                            }
                        }
                        // ================= LỆNH TOPIC =================
                        else if (strncmp(cmd, "TOPIC ", 6) == 0) {
                            if (!me->is_op) send_str(me->fd, "203 DENIED\n");
                            else {
                                send_str(me->fd, "100 OK\n");
                                sprintf(out, "TOPIC %s %s\n", me->nick, cmd + 6);
                                broadcast(fds, clients, nfds, out, me->fd);
                            }
                        }
                        // ================= LỆNH KICK =================
                        else if (strncmp(cmd, "KICK ", 5) == 0) {
                            if (!me->is_op) send_str(me->fd, "203 DENIED\n");
                            else {
                                char *target = cmd + 5;
                                int target_idx = -1;
                                for (int j = 1; j < nfds; j++) 
                                    if (fds[j].fd != -1 && strcmp(clients[j].nick, target) == 0) target_idx = j;
                                
                                if (target_idx != -1) {
                                    send_str(me->fd, "100 OK\n");
                                    
                                    // Chỉ gọi broadcast một lần duy nhất
                                    sprintf(out, "KICK %s %s\n", target, me->nick);
                                    broadcast(fds, clients, nfds, out, me->fd);
                                    
                                    // Ngắt kết nối mục tiêu âm thầm
                                    close(fds[target_idx].fd);
                                    fds[target_idx].fd = -1;
                                    clients[target_idx].nick[0] = '\0';
                                    clients[target_idx].is_op = 0;
                                } else send_str(me->fd, "202 UNKNOWN NICKNAME\n");
                            }
                        }
                        // ================= LỆNH QUIT =================
                        else if (strcmp(cmd, "QUIT") == 0) {
                            send_str(me->fd, "100 OK\n");
                            sprintf(out, "QUIT %s\n", me->nick);
                            broadcast(fds, clients, nfds, out, me->fd);
                            
                            close(me->fd);
                            fds[i].fd = -1;
                            me->nick[0] = '\0';
                            me->is_op = 0;
                        }

                        cmd = strtok(NULL, "\n"); 
                    }
                }
            }
        }

        // 3. DỌN DẸP MẢNG POLL
        for (int i = 1; i < nfds; i++) {
            if (fds[i].fd == -1) {
                fds[i] = fds[nfds - 1];
                clients[i] = clients[nfds - 1];
                nfds--; i--;
            }
        }
    }
    return 0;
}