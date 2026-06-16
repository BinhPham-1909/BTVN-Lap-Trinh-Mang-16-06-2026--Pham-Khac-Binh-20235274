#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>

// Bảng màu ANSI để làm giao diện
#define RESET   "\x1b[0m"
#define RED     "\x1b[31m"
#define GREEN   "\x1b[32m"
#define YELLOW  "\x1b[33m"
#define BLUE    "\x1b[34m"
#define MAGENTA "\x1b[35m"
#define CYAN    "\x1b[36m"

// Hàm xử lý các gói tin thô từ Server
void print_formatted_message(char *raw_msg) {
    if (strlen(raw_msg) == 0) return;

    // Các phản hồi hệ thống (Mã 100, 20X)
    if (strncmp(raw_msg, "100", 3) == 0) {
        //không hiện thông báo gì cả
    } 
    else if (strncmp(raw_msg, "20", 2) == 0) {
        printf(RED "[!] LỖI: %s\n" RESET, raw_msg);
    }
    // Lệnh JOIN: Có người vào phòng
    else if (strncmp(raw_msg, "JOIN ", 5) == 0) {
        printf(YELLOW "[HỆ THỐNG] >>> %s đã tham gia phòng chat.\n" RESET, raw_msg + 5);
    }
    // Lệnh MSG: Tin nhắn tổng
    else if (strncmp(raw_msg, "MSG ", 4) == 0) {
        char *sender = raw_msg + 4;
        char *content = strchr(sender, ' ');
        if (content != NULL) {
            *content = '\0'; content++;
            printf(CYAN "[%s]: " RESET "%s\n", sender, content);
        }
    }
    // Lệnh PMSG: Tin nhắn riêng
    else if (strncmp(raw_msg, "PMSG ", 5) == 0) {
        char *sender = raw_msg + 5;
        char *content = strchr(sender, ' ');
        if (content != NULL) {
            *content = '\0'; content++;
            printf(MAGENTA "[%s (Nhắn riêng)]: " RESET "%s\n", sender, content);
        }
    }
    // Lệnh OP: Quyền quản trị
    else if (strncmp(raw_msg, "OP ", 3) == 0) {
        printf(YELLOW "[HỆ THỐNG] *** %s đã trở thành Quản trị viên (OP) ***\n" RESET, raw_msg + 3);
    }
    // Lệnh TOPIC: Đổi chủ đề
    else if (strncmp(raw_msg, "TOPIC ", 6) == 0) {
        char *setter = raw_msg + 6;
        char *topic = strchr(setter, ' ');
        if (topic != NULL) {
            *topic = '\0'; topic++;
            printf(YELLOW "[HỆ THỐNG] *** %s đã đổi chủ đề phòng thành: " BLUE "%s ***\n" RESET, setter, topic);
        }
    }
    // Lệnh KICK: Đuổi người
    else if (strncmp(raw_msg, "KICK ", 5) == 0) {
        char *target = raw_msg + 5;
        char *kicker = strchr(target, ' ');
        if (kicker != NULL) {
            *kicker = '\0'; kicker++;
            printf(RED "[HỆ THỐNG] <<< %s đã bị KICK khỏi phòng bởi %s.\n" RESET, target, kicker);
        }
    }
    // Lệnh QUIT: Thoát
    else if (strncmp(raw_msg, "QUIT ", 5) == 0) {
        printf(YELLOW "[HỆ THỐNG] <<< %s đã thoát khỏi phòng.\n" RESET, raw_msg + 5);
    }
    // Bắt các chuỗi lạ
    else {
        printf("%s\n", raw_msg);
    }
}

int main(int argc, char *argv[]) {
    char *server_ip = "127.0.0.1";
    int port = 8080;
    
    if (argc == 3) {
        server_ip = argv[1];
        port = atoi(argv[2]);
    }

    int client_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(server_ip);
    server_addr.sin_port = htons(port);

    if (connect(client_sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Khong the ket noi den Chat Server");
        return 1;
    }

    printf(GREEN "========================================\n");
    printf("   KẾT NỐI MÁY CHỦ THÀNH CÔNG!\n");
    printf("========================================\n" RESET);
    printf("Các lệnh hỗ trợ:\n");
    printf("- Tham gia   : JOIN <nickname>\n");
    printf("- Chat tổng  : MSG <nội dung>\n");
    printf("- Chat riêng : PMSG <nickname_người_nhận> <nội dung>\n");
    printf("- (OP) Đổi OP: OP <nickname_người_mới>\n");
    printf("- (OP) Chủ đề: TOPIC <nội dung>\n");
    printf("- (OP) Đuổi  : KICK <nickname>\n");
    printf("- Thoát      : QUIT\n");
    printf("----------------------------------------\n");
    printf("Nhập lệnh để bắt đầu (VD: JOIN binh):\n");
    //khởi tạo poll để bắt các sự kiện 
    struct pollfd fds[2];
    fds[0].fd = STDIN_FILENO; 
    fds[0].events = POLLIN;
    fds[1].fd = client_sock;  
    fds[1].events = POLLIN;

    char buf[2048];

    while (1) {
        int ret = poll(fds, 2, -1); 
        if (ret < 0) break;

        // 1. NGƯỜI DÙNG GÕ PHÍM VÀ BẤM ENTER
        if (fds[0].revents & POLLIN) {
            memset(buf, 0, sizeof(buf));
            fgets(buf, sizeof(buf), stdin);
            
            // xóa dấu ngắt dòng đối với lệnh fgets
            buf[strcspn(buf, "\r\n")] = '\0';
            
            if(strlen(buf) > 0) {
                char out[2048];
                sprintf(out, "%s\n", buf); // Nối \n vào cuối lệnh
                send(client_sock, out, strlen(out), 0);
                
                // Nếu người dùng gõ lệnh QUIT, thoát ứng dụng
                if (strcmp(buf, "QUIT") == 0) {
                    printf(YELLOW "Đang thoát chương trình...\n" RESET);
                    break;
                }
            }
        }

        // 2. SERVER GỬI GÓI TIN ĐẾN
        if (fds[1].revents & POLLIN) {
            memset(buf, 0, sizeof(buf));
            int bytes = recv(client_sock, buf, sizeof(buf) - 1, 0);
            
            if (bytes <= 0) {
                printf(RED "\n[!] Mất kết nối với Server!\n" RESET);
                break;
            }
            
            buf[bytes] = '\0';
            
            // TCP Stream có thể dính chùm nhiều lệnh vào 1 gói tin, cần tách bằng \n
            char *line = strtok(buf, "\n");
            while (line != NULL) {
                // Xóa \r nếu có
                int len = strlen(line);
                if (len > 0 && line[len-1] == '\r') line[len-1] = '\0';
                
                print_formatted_message(line); // Đưa qua bộ dịch giao diện
                
                line = strtok(NULL, "\n");
            }
        }
    }

    close(client_sock);
    return 0;
}