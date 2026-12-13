#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <errno.h>
#include <arpa/inet.h>
#include <dirent.h>

#define BLOCK_SIZE 1024
#define DIR_PATH "server_playlist"

static int send_message(int socket_fd, const char *message,
                        const struct sockaddr_in *client, socklen_t client_len)
{
    return sendto(socket_fd, message, strlen(message), 0,
                  (const struct sockaddr *)client, client_len) == -1;
}

static int valid_song_name(const char *song_name)
{
    return song_name[0] != '\0' && strchr(song_name, '/') == NULL &&
           strchr(song_name, '\\') == NULL && strcmp(song_name, ".") != 0 &&
           strcmp(song_name, "..") != 0;
}

int main()
{
    // Tạo Socket UDP
    int sender_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sender_socket == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    // Thiết lập địa chỉ và cổng cho socket
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9090);
    addr.sin_addr.s_addr = INADDR_ANY;
    // Thiết lập cấu trúc lưu đỉa socket của client
    struct sockaddr_in client_socket;
    socklen_t client_socket_len = sizeof(client_socket);

    // Liên kết socket với địa chỉ và cổng
    if (bind(sender_socket, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(sender_socket);
        exit(EXIT_FAILURE);
    }

    printf("UDP Receiver is listening on port %d...\n", ntohs(addr.sin_port));
    char buffer[1024];
    while (1)
    {
        // Nhận dữ liệu từ client
        memset(buffer, 0, sizeof(buffer));
        int ret = recvfrom(sender_socket, buffer, sizeof(buffer) - 1, 0, (struct sockaddr *)&client_socket, &client_socket_len);
        if (ret == -1)
        {
            perror("recvfrom");
            close(sender_socket);
            exit(EXIT_FAILURE);
        }
        else
        {
            buffer[ret] = '\0';
            while (ret > 0 && (buffer[ret - 1] == '\r' || buffer[ret - 1] == '\n')){
                buffer[--ret] = 0;
            }

            if (strcmp(buffer, "GETLIST") == 0){
                DIR *directory = opendir(DIR_PATH);
                if (directory == NULL){
                    char error_msg[1024];
                    snprintf(error_msg, sizeof(error_msg), "ERROR Cannot open playlist: %s", strerror(errno));
                    send_message(sender_socket, error_msg, &client_socket, client_socket_len);
                    continue;
                }
                struct dirent *entry;
                while ((entry = readdir(directory)) != NULL){
                    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                        continue;
                    if (send_message(sender_socket, entry->d_name, &client_socket, client_socket_len)){
                        perror("sendto");
                        closedir(directory);
                        close(sender_socket);
                        return EXIT_FAILURE;
                    }
                }
                closedir(directory);
                send_message(sender_socket, "END_OF_LIST", &client_socket, client_socket_len);
            } else if (strncmp(buffer, "GETSONG ", 8) == 0) {
                char *song_name = buffer + 8;
                printf("Song name: %s\n", song_name);
                if (!valid_song_name(song_name)) {
                    send_message(sender_socket, "ERROR Invalid song name", &client_socket, client_socket_len);
                    continue;
                }
                char song_path[1024];
                int path_length = snprintf(song_path, sizeof(song_path), "%s/%s", DIR_PATH, song_name);
                if (path_length < 0 || (size_t)path_length >= sizeof(song_path)) {
                    send_message(sender_socket, "ERROR Song path is too long", &client_socket, client_socket_len);
                    continue;
                }
                FILE *file = fopen(song_path, "rb");
                if (file == NULL){
                    perror("fopen");
                    char error_msg[1024];
                    snprintf(error_msg, sizeof(error_msg), "ERROR Cannot open song: %s", strerror(errno));
                    send_message(sender_socket, error_msg, &client_socket, client_socket_len);
                    continue;
                }
                if (fseek(file, 0, SEEK_END) != 0) {
                    fclose(file);
                    send_message(sender_socket, "ERROR Cannot read song size", &client_socket, client_socket_len);
                    continue;
                }
                long file_size = ftell(file);
                rewind(file);
                if (file_size < 0) {
                    fclose(file);
                    send_message(sender_socket, "ERROR Cannot read song size", &client_socket, client_socket_len);
                    continue;
                }
                char size_message[64];
                snprintf(size_message, sizeof(size_message), "OK %ld", file_size);
                if (send_message(sender_socket, size_message, &client_socket, client_socket_len)) {
                    perror("sendto");
                    fclose(file);
                    close(sender_socket);
                    return EXIT_FAILURE;
                }
                char data[BLOCK_SIZE];
                size_t bytes_read;
                while ((bytes_read = fread(data, 1, sizeof(data), file)) > 0) {
                    ssize_t bytes_sent = sendto(sender_socket, data, bytes_read, 0, (struct sockaddr *)&client_socket, client_socket_len);
                    if (bytes_sent == -1) {
                        perror("sendto");
                        fclose(file);
                        close(sender_socket);
                        exit(EXIT_FAILURE);
                    }
                }
                fclose(file);
            } else{
                printf("Received unknown command: %s\n", buffer);
                char error_msg[1024];
                snprintf(error_msg, sizeof(error_msg), "ERROR Unknown command: %.990s", buffer);
                send_message(sender_socket, error_msg, &client_socket, client_socket_len);
            }
        }
    }
}