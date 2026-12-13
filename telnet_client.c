#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8888
#define BUFFER_SIZE 1024

int main(void)
{
    int client_socket;
    struct sockaddr_in server_addr;
    char buffer[BUFFER_SIZE];

    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket < 0) {
        perror("socket");
        return 1;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);

    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(client_socket);
        return 1;
    }

    if (connect(client_socket,
                (struct sockaddr *)&server_addr,
                sizeof(server_addr)) < 0) {
        perror("connect");
        close(client_socket);
        return 1;
    }

    /* Server gửi lời chào trước */
    int received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    if (received > 0) {
        buffer[received] = '\0';
        printf("%s", buffer);
    }

    /* Nhập lệnh gửi đến server */
    printf("Nhap lenh: ");
    if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
        close(client_socket);
        return 1;
    }

    size_t length = strlen(buffer);

    /* Đảm bảo lệnh kết thúc bằng newline */
    if (length == 0 || buffer[length - 1] != '\n') {
        buffer[length] = '\n';
        buffer[length + 1] = '\0';
        length++;
    }

    if (send(client_socket, buffer, length, 0) < 0) {
        perror("send");
        close(client_socket);
        return 1;
    }

    /* Nhận kết quả cho đến khi server đóng kết nối */
    printf("\nKet qua:\n");

    while ((received = recv(client_socket, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[received] = '\0';
        printf("%s", buffer);
    }

    if (received < 0) {
        perror("recv");
    }

    close(client_socket);
    return 0;
}