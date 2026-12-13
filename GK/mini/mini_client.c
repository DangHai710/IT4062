#define _POSIX_C_SOURCE 200809L

/*
 * Khung client TCP chung:
 * 1. Phân tích tham số dòng lệnh.
 * 2. Tạo socket và kết nối đến server.
 * 3. Nhận lời chào và hiển thị.
 * 4. Nhập lệnh từ bàn phím, thêm '\n'.
 * 5. Gửi hết dữ liệu bằng send_all().
 * 6. Nhận đúng từng dòng phản hồi.
 * 7. Nếu LIST thì tiếp tục nhận tới END.
 * 8. Nếu QUIT thì đóng socket.
 */

#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_LINE 1024

/* Gửi hết một lệnh/response kể cả khi send() gửi thiếu. */

/* NHIEM_VU_8: send() có thể chỉ gửi một phần -> gọi lại phần còn lại. */
static int send_all(int socket_fd, const char *data, size_t length)
{
    while (length > 0) {
        ssize_t sent = send(socket_fd, data, length, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (sent == 0)
            return -1;
        data += sent;
        length -= (size_t)sent;
    }
    return 0;
}

/* NHIEM_VU_3: nhận một dòng kết thúc bằng '\n', không phụ thuộc số lần recv(). */
static int receive_line(int socket_fd, char line[MAX_LINE])
{
    size_t length = 0;

    for (;;) {
        char character;
        ssize_t received = recv(socket_fd, &character, 1, 0);
        if (received < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (received == 0)
            return 0;

        if (character == '\n') {
            if (length > 0 && line[length - 1] == '\r')
                length--;
            line[length] = '\0';
            return 1;
        }
        if (length >= MAX_LINE - 1)
            return -1;
        line[length++] = character;
    }
}

/* NHIEM_VU_1: kiểm tra tham số port trước khi gọi socket/connect. */
static int parse_port(const char *text, unsigned long *port)
{
    /* Chuyển chuỗi port thành số và từ chối giá trị ngoài phạm vi TCP. */
    char *end = NULL;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value < 1 || value > 65535)
        return 0;
    *port = value;
    return 1;
}

/* NHIEM_VU_8: lấy tên lệnh đầu tiên để biết kết quả sẽ gồm nhiều dòng hay không. */
static int command_is(const char *line, const char *name)
{
    char copy[MAX_LINE];
    char *save = NULL;
    char *first;

    snprintf(copy, sizeof(copy), "%s", line);
    first = strtok_r(copy, " \t\r\n", &save);
    return first != NULL && strcmp(first, name) == 0;
}

int main(int argc, char **argv)
{
    /* Tham số đầu tiên là IP/hostname server, tham số thứ hai là port. */
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned long port;
    if (!parse_port(argv[2], &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[2]);
        return EXIT_FAILURE;
    }

    /* getaddrinfo hỗ trợ IPv4/IPv6 và tên máy chủ; kết quả có thể nhiều địa chỉ. */
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    int lookup = getaddrinfo(argv[1], argv[2], &hints, &addresses);
    if (lookup != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(lookup));
        return EXIT_FAILURE;
    }

    /* Thử từng địa chỉ cho đến khi kết nối được; sau đó giải phóng danh sách. */
    int socket_fd = -1;
    for (address = addresses; address != NULL; address = address->ai_next) {
        socket_fd = socket(address->ai_family, address->ai_socktype,
                           address->ai_protocol);
        if (socket_fd < 0)
            continue;
        if (connect(socket_fd, address->ai_addr, address->ai_addrlen) == 0)
            break;
        close(socket_fd);
        socket_fd = -1;
    }
    freeaddrinfo(addresses);

    if (socket_fd < 0) {
        perror("connect");
        return EXIT_FAILURE;
    }

    /* NHIEM_VU_8: server báo tình trạng kết nối ngay sau khi accept(). */
    char response[MAX_LINE];
    int status = receive_line(socket_fd, response);
    if (status != 1) {
        fprintf(stderr, "Failed to receive greeting\n");
        close(socket_fd);
        return EXIT_FAILURE;
    }
    printf("S: %s\n", response);
    if (strcmp(response, "503 SERVER_BUSY") == 0) {
        close(socket_fd);
        return EXIT_SUCCESS;
    }

    /* NHIEM_VU_8: mỗi vòng đọc một lệnh và gửi nguyên dòng kèm '\n'. */
    char command[MAX_LINE];
    while (printf("C: "), fflush(stdout),
           fgets(command, sizeof(command), stdin) != NULL) {
        size_t length = strlen(command);

        /* Đảm bảo lệnh gửi lên luôn kết thúc newline; bỏ phần dư nếu quá dài. */
        if (length > 0 && command[length - 1] == '\n') {
            /* fgets đã đọc \n; giữ nó làm delimiter của protocol. */
        } else {
            if (!feof(stdin)) {
                int character;
                while ((character = getchar()) != '\n' && character != EOF) {}
                fprintf(stderr, "Command is too long\n");
                continue;
            }
            command[length++] = '\n';
        }

        int is_list = command_is(command, "LIST");
        int is_quit = command_is(command, "QUIT");

        if (send_all(socket_fd, command, length) < 0) {
            perror("send");
            break;
        }

        /* Mỗi lệnh có ít nhất một dòng phản hồi trạng thái từ server. */
        status = receive_line(socket_fd, response);
        if (status != 1) {
            fprintf(stderr, "Connection closed or response is invalid\n");
            break;
        }
        printf("S: %s\n", response);

        /* NHIEM_VU_5: LIST không kết thúc ở dòng 200 OK; đọc tới END. */
        if (is_list && strcmp(response, "200 OK") == 0) {
            for (;;) {
                status = receive_line(socket_fd, response);
                if (status != 1) {
                    fprintf(stderr, "Connection closed during LIST\n");
                    close(socket_fd);
                    return EXIT_FAILURE;
                }
                printf("S: %s\n", response);
                if (strcmp(response, "END") == 0)
                    break;
            }
        }

        /* NHIEM_VU_7: QUIT thành công do server nói đóng kết nối. */
        if (is_quit && strcmp(response, "200 OK") == 0)
            break;
    }

    close(socket_fd);
    return EXIT_SUCCESS;
}
