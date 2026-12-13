#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_LINE 1024

/* Gửi đủ dữ liệu kể cả khi lần gọi send() đầu tiên gửi chưa hết. */
static int send_all(int socket_fd, const char *data, size_t length)
{
    while (length > 0) {
        ssize_t sent = send(socket_fd, data, length, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            return -1;
        }
        data += sent;
        length -= (size_t)sent;
    }
    return 0;
}

/* Returns 1 for a complete line, 0 for EOF/error, and -1 for an overlong line. */
/* Giao thức dùng newline phân cách phản hồi; bỏ CR để hỗ trợ CRLF. */
static int receive_line(int socket_fd, char line[MAX_LINE])
{
    size_t length = 0;
    int overlong = 0;

    for (;;) {
        char character;
        ssize_t received = recv(socket_fd, &character, 1, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received <= 0) {
            return 0;
        }
        if (character == '\n') {
            if (overlong) {
                return -1;
            }
            if (length > 0 && line[length - 1] == '\r') {
                length--;
            }
            line[length] = '\0';
            return 1;
        }
        if (character == '\0' || length >= MAX_LINE - 1) {
            overlong = 1;
        } else if (!overlong) {
            line[length++] = character;
        }
    }
}

static int parse_port(const char *text, char **end, unsigned long *port)
{
    /* Kiểm tra cổng trước khi phân giải địa chỉ và kết nối. */
    errno = 0;
    unsigned long value = strtoul(text, end, 10);
    if (errno != 0 || *end == text || **end != '\0' ||
        value < 1 || value > 65535) {
        return 0;
    }
    *port = value;
    return 1;
}

static int command_is(const char *line, const char *expected)
{
    /* Nhận diện lệnh LIST/QUIT để client biết cách đọc phản hồi nhiều dòng. */
    char copy[MAX_LINE];
    snprintf(copy, sizeof(copy), "%s", line);
    char *save_pointer = NULL;
    char *first = strtok_r(copy, " \t\r\n", &save_pointer);
    char *second = strtok_r(NULL, " \t\r\n", &save_pointer);
    return first != NULL && second == NULL && strcmp(first, expected) == 0;
}

static void discard_input_line(void)
{
    /* Bỏ phần còn lại của lệnh quá dài để lần fgets() sau bắt đầu từ dòng mới. */
    int character;
    while ((character = getchar()) != '\n' && character != EOF) {
    }
}

int main(int argc, char **argv)
{
    /* Client nhận địa chỉ server và port từ dòng lệnh. */
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *port_end = NULL;
    unsigned long port;
    if (!parse_port(argv[2], &port_end, &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[2]);
        return EXIT_FAILURE;
    }

    /* getaddrinfo cho phép dùng IPv4, IPv6 hoặc hostname. */
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *addresses = NULL;
    int lookup_error = getaddrinfo(argv[1], argv[2], &hints, &addresses);
    if (lookup_error != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(lookup_error));
        return EXIT_FAILURE;
    }

    /* Thử lần lượt các địa chỉ trả về cho đến khi connect() thành công. */
    int client_socket = -1;
    for (struct addrinfo *address = addresses;
         address != NULL;
         address = address->ai_next) {
        client_socket = socket(address->ai_family, address->ai_socktype,
                               address->ai_protocol);
        if (client_socket < 0) {
            continue;
        }
        if (connect(client_socket, address->ai_addr, address->ai_addrlen) == 0) {
            break;
        }
        close(client_socket);
        client_socket = -1;
    }
    freeaddrinfo(addresses);
    if (client_socket < 0) {
        perror("connect");
        return EXIT_FAILURE;
    }

    /* Server gửi dòng chào/trạng thái ngay sau khi kết nối. */
    char response[MAX_LINE];
    if (receive_line(client_socket, response) != 1) {
        fprintf(stderr, "Failed to receive server greeting\n");
        close(client_socket);
        return EXIT_FAILURE;
    }
    printf("%s\n", response);
    if (strcmp(response, "503 SERVER_BUSY") == 0) {
        close(client_socket);
        return EXIT_SUCCESS;
    }

    /* Vòng lặp nhập lệnh, gửi đi và nhận phản hồi từ server. */
    char command[MAX_LINE];
    while (printf("> "), fflush(stdout), fgets(command, sizeof(command), stdin) != NULL) {
        size_t length = strlen(command);
        int has_newline = length > 0 && command[length - 1] == '\n';
        if (!has_newline && !feof(stdin)) {
            discard_input_line();
            fprintf(stderr, "Command is too long (maximum %d characters)\n",
                    MAX_LINE - 2);
            continue;
        }
        if (length == 0 || (!has_newline && length >= sizeof(command) - 1)) {
            fprintf(stderr, "Command is too long\n");
            continue;
        }
        if (!has_newline) {
            command[length++] = '\n';
        }

        /* Ghi nhớ lệnh trước khi gửi vì server sẽ trả thêm các dòng nếu là LIST. */
        int is_list = command_is(command, "LIST");
        int is_quit = command_is(command, "QUIT");
        if (send_all(client_socket, command, length) < 0) {
            perror("send");
            break;
        }

        int line_status = receive_line(client_socket, response);
        if (line_status != 1) {
            fprintf(stderr, "Connection closed while waiting for response\n");
            break;
        }
        printf("%s\n", response);

        /* LIST thành công gồm nhiều dòng sản phẩm, kết thúc bằng END. */
        if (is_list && strcmp(response, "200 OK") == 0) {
            for (;;) {
                line_status = receive_line(client_socket, response);
                if (line_status != 1) {
                    fprintf(stderr, "Connection closed while receiving product list\n");
                    close(client_socket);
                    return EXIT_FAILURE;
                }
                printf("%s\n", response);
                if (strcmp(response, "END") == 0) {
                    break;
                }
            }
        }

        /* Chỉ rời vòng lặp khi server xác nhận QUIT thành công. */
        if (is_quit && strcmp(response, "200 OK") == 0) {
            break;
        }
    }

    close(client_socket);
    return EXIT_SUCCESS;
}
