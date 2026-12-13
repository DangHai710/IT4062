#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/time.h>

#define BLOCK_SIZE 1024

int main()
{
    // Tạo Socket UDP
    int sender_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sender_socket == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }
    struct timeval timeout = {5, 0};
    setsockopt(sender_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    // Thiết lập địa chỉ và cổng cho socket
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9090);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    
    char buffer[1024];
    while (1){
        printf("Enter message to send: ");
        memset(buffer, 0, sizeof(buffer));
        if (fgets(buffer, sizeof(buffer), stdin) == NULL)
            break;
        buffer[strcspn(buffer, "\n")] = 0; // Remove newline character
        // Gửi dữ liệu đến server
        ssize_t bytes_sent = sendto(sender_socket, buffer, strlen(buffer), 0, (struct sockaddr *)&addr, sizeof(addr));
    
        if (bytes_sent == -1)
        {
            perror("sendto");
            close(sender_socket);
            exit(EXIT_FAILURE);
        } else if (strcmp(buffer, "GETLIST") == 0){
             // Nhận dữ liệu phản hồi từ server
            while (0==0) {
                memset(buffer, 0, sizeof(buffer));
                struct sockaddr_in server_addr;
                socklen_t server_addr_len = sizeof(server_addr);
                ssize_t bytes_received = recvfrom(sender_socket, buffer, sizeof(buffer) - 1, 0, (struct sockaddr *)&server_addr, &server_addr_len);
                if (bytes_received == -1)
                {
                    perror("recvfrom");
                    close(sender_socket);
                    exit(EXIT_FAILURE);
                }
                // Xử lý dữ liệu nhận được
                buffer[bytes_received] = '\0';
                printf("Received: %s\n", buffer);
                if (strcmp(buffer, "END_OF_LIST") == 0) {
                    break; // End of list
                }
            }
        } else if (strncmp(buffer, "GETSONG ", 8) == 0){
            char song_name[sizeof(buffer)];
            snprintf(song_name, sizeof(song_name), "%s", buffer + 8);
            if (*song_name == '\0' || strchr(song_name, '/') != NULL || strchr(song_name, '\\') != NULL) {
                printf("Invalid song name\n");
                continue;
            }
            FILE *file = fopen(song_name, "wb");
            if (file == NULL) {
                perror("fopen");
                continue;
            }  

            struct sockaddr_in server_addr;
            socklen_t server_addr_len = sizeof(server_addr);
            ssize_t bytes_received = recvfrom(sender_socket, buffer, sizeof(buffer) - 1, 0, (struct sockaddr *)&server_addr, &server_addr_len);
                if (bytes_received == -1) {
                    perror("recvfrom");
                    fclose(file);
                    close(sender_socket);
                    exit(EXIT_FAILURE);
                }
                buffer[bytes_received] = '\0';
                if (strncmp(buffer, "ERROR ", 6) == 0) {
                    printf("Server error: %s\n", buffer + 6);
                    fclose(file);
                    remove(song_name);
                    continue;
                }
                long expected_size;
                if (sscanf(buffer, "OK %ld", &expected_size) != 1 || expected_size < 0) {
                    printf("Invalid server response\n");
                    fclose(file);
                    remove(song_name);
                    continue;
                }
                long received_size = 0;
                while (received_size < expected_size) {
                    server_addr_len = sizeof(server_addr);
                    bytes_received = recvfrom(sender_socket, buffer, BLOCK_SIZE, 0, (struct sockaddr *)&server_addr, &server_addr_len);
                    if (bytes_received == -1) {
                        perror("recvfrom");
                        fclose(file);
                        close(sender_socket);
                        return EXIT_FAILURE;
                    }
                    if (bytes_received > expected_size - received_size) {
                        printf("Received more data than expected\n");
                        fclose(file);
                        remove(song_name);
                        close(sender_socket);
                        return EXIT_FAILURE;
                    }
                    fwrite(buffer, 1, bytes_received, file);
                    received_size += bytes_received;
                }
            printf("Download complete: %s\n", song_name);
            fclose(file);
        } else {
            struct sockaddr_in server_addr;
            socklen_t server_addr_len = sizeof(server_addr);
            ssize_t bytes_received = recvfrom(sender_socket, buffer, sizeof(buffer) - 1, 0,
                                              (struct sockaddr *)&server_addr, &server_addr_len);
            if (bytes_received == -1) {
                perror("recvfrom");
                close(sender_socket);
                return EXIT_FAILURE;
            }
            buffer[bytes_received] = '\0';
            printf("Server: %s\n", buffer);
        }
        
    }
}