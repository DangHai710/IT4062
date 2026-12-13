#define _POSIX_C_SOURCE 200809L

/*
 * Khung server TCP chung:
 * 1. Tạo/bind/listen socket.
 * 2. Dùng pthread để accept nhiều client.
 * 3. Mỗi socket tự lưu username đăng nhập.
 * 4. Đọc lệnh theo từng dòng '\n' để xử lý phân mảnh/gộp TCP.
 * 5. Xử lý LOGIN/LIST/ORDER/QUIT.
 * 6. Khóa dữ liệu dùng chung trước khi đọc hoặc cập nhật.
 * 7. Giới hạn tối đa 32 kết nối đồng thời.
 *
 * Khi làm bài khác: thay Product, valid_account(), và switch lệnh.
 * Giữ nguyên phần socket, recv_line, send_all, pthread và mutex.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 32
#define MAX_LINE 1024
#define PRODUCT_COUNT 3

/* Mô tả một sản phẩm; mảng products bên dưới là kho hàng trong bộ nhớ. */
typedef struct {
    char id[4];
    char name[16];
    long long price;
    int stock;
} Product;

typedef struct {
    int socket_fd;
} ClientArgument;

/* Dữ liệu dùng chung giữa các thread xử lý client. */
static Product products[PRODUCT_COUNT] = {
    {"P01", "Mouse", 100000, 10},
    {"P02", "Keyboard", 200000, 20},
    {"P03", "Monitor", 2000000, 5}
};

/* NHIEM_VU_2: đếm số kết nối; NHIEM_VU_6: bảo vệ dữ liệu chung. */
static int active_clients;
static pthread_mutex_t client_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t data_mutex = PTHREAD_MUTEX_INITIALIZER;

/* NHIEM_VU_7: send() có thể trả về ít byte; gửi lại phần chưa gửi. */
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

static int send_line(int socket_fd, const char *line)
{
    /* Quy ước phản hồi dạng dòng: caller phải đưa newline vào cuối chuỗi. */
    return send_all(socket_fd, line, strlen(line));
}

/* NHIEM_VU_3: nâng cao - gom byte bởi recv() thành dòng '\n'. */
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

/* NHIEM_VU_4: kiểm tra tài khoản theo dữ liệu đề bài. */
static int valid_account(const char *username)
{
    char expected[8];
    for (int number = 1; number <= 32; number++) {
        snprintf(expected, sizeof(expected), "user%02d", number);
        if (strcmp(username, expected) == 0)
            return 1;
    }
    return 0;
}

/* NHIEM_VU_5: kiểm tra số lượng là số nguyên dương. */
static int parse_quantity(const char *text, int *quantity)
{
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value <= 0 || value > INT_MAX)
        return 0;
    *quantity = (int)value;
    return 1;
}

/* NHIEM_VU_5: tìm sản phẩm trong mảng dữ liệu dùng chung. */
static int find_product(const char *id)
{
    for (int index = 0; index < PRODUCT_COUNT; index++) {
        if (strcmp(products[index].id, id) == 0)
            return index;
    }
    return -1;
}

/* NHIEM_VU_5: LIST chỉ gửi khi client đã LOGIN thành công. */
static int send_product_list(int socket_fd)
{
    Product snapshot[PRODUCT_COUNT];

    /* Chụp toàn bộ kho trong vùng khóa; gửi snapshot sau khi nhả khóa. */
    pthread_mutex_lock(&data_mutex);
    memcpy(snapshot, products, sizeof(snapshot));
    pthread_mutex_unlock(&data_mutex);

    if (send_line(socket_fd, "200 OK\n") < 0)
        return -1;

    for (int index = 0; index < PRODUCT_COUNT; index++) {
        char line[MAX_LINE];
        int length = snprintf(line, sizeof(line),
                              "%s|%s|%lld|%d\n",
                              snapshot[index].id,
                              snapshot[index].name,
                              snapshot[index].price,
                              snapshot[index].stock);
        if (length < 0 || (size_t)length >= sizeof(line))
            return -1;
        if (send_all(socket_fd, line, (size_t)length) < 0)
            return -1;
    }
    return send_line(socket_fd, "END\n");
}

/* NHIEM_VU_2 + NHIEM_VU_4 + NHIEM_VU_5: luồng riêng cho từng client. */
static void *handle_client(void *argument)
{
    /* Hàm chạy trong thread riêng; socket và username thuộc phiên client này. */
    ClientArgument *client = argument;
    int socket_fd = client->socket_fd;
    free(client);

    char username[32] = "";
    char line[MAX_LINE];

    /* Khi accept thành công, server bắt buộc gửi lời chào. */
    if (send_line(socket_fd, "200 OK\n") < 0)
        goto cleanup;

    while (1) {
        int status = receive_line(socket_fd, line);

        /* NHIEM_VU_7: recv=0 hoặc lỗi -> client mất kết nối. */
        if (status == 0)
            break;
        if (status < 0) {
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                break;
            continue;
        }

        /* NHIEM_VU_5: tách lệnh bằng khoảng trắng/tab. */
        char *tokens[4];
        int token_count = 0;
        char *save = NULL;
        for (char *token = strtok_r(line, " \t", &save);
             token != NULL;
             token = strtok_r(NULL, " \t", &save)) {
            if (token_count < 4)
                tokens[token_count] = token;
            token_count++;
        }

        /* Không có lệnh hoặc sai số tham số sẽ nhận phản hồi BAD_REQUEST. */
        if (token_count == 0) {
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                break;
            continue;
        }

        if (strcmp(tokens[0], "LOGIN") == 0) {
            /* NHIEM_VU_5: LOGIN sai cú pháp, sai tài khoản. */
            if (token_count != 2) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                    break;
            } else if (!valid_account(tokens[1])) {
                if (send_line(socket_fd, "403 INVALID_ACCOUNT\n") < 0)
                    break;
            } else {
                snprintf(username, sizeof(username), "%s", tokens[1]);
                if (send_line(socket_fd, "200 OK\n") < 0)
                    break;
            }
        } else if (strcmp(tokens[0], "LIST") == 0) {
            /* NHIEM_VU_4: LIST không được dùng trước LOGIN. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                    break;
            } else if (username[0] == '\0') {
                if (send_line(socket_fd, "401 NOT_LOGGED_IN\n") < 0)
                    break;
            } else if (send_product_list(socket_fd) < 0) {
                break;
            }
        } else if (strcmp(tokens[0], "ORDER") == 0) {
            int quantity;

            if (token_count != 3 || !parse_quantity(tokens[2], &quantity)) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                    break;
            } else if (username[0] == '\0') {
                if (send_line(socket_fd, "401 NOT_LOGGED_IN\n") < 0)
                    break;
            } else {
                int index = find_product(tokens[1]);
                if (index < 0) {
                    if (send_line(socket_fd, "404 PRODUCT_NOT_FOUND\n") < 0)
                        break;
                } else {
                    char response[64];

                    /* Kiểm tra và trừ tồn kho nguyên tử để các đơn hàng không vượt kho. */
                    pthread_mutex_lock(&data_mutex);
                    if (products[index].stock < quantity) {
                        pthread_mutex_unlock(&data_mutex);
                        if (send_line(socket_fd,
                                      "409 INSUFFICIENT_STOCK\n") < 0)
                            break;
                    } else {
                        products[index].stock -= quantity;
                        long long total =
                            products[index].price * quantity;
                        pthread_mutex_unlock(&data_mutex);

                        snprintf(response, sizeof(response),
                                 "200 OK %lld\n", total);
                        if (send_line(socket_fd, response) < 0)
                            break;
                    }
                }
            }
        } else if (strcmp(tokens[0], "QUIT") == 0) {
            /* NHIEM_VU_7: gửi OK rồi đóng socket sau xử lý lệnh. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                    break;
            } else {
                send_line(socket_fd, "200 OK\n");
                break;
            }
        } else {
            /* NHIEM_VU_5: mọi lệnh ngoài danh sách đều là BAD_REQUEST. */
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0)
                break;
        }
    }

cleanup:
    close(socket_fd);

    /* NHIEM_VU_7: trả số client đang hoạt động về bình thường. */
    pthread_mutex_lock(&client_mutex);
    active_clients--;
    pthread_mutex_unlock(&client_mutex);
    return NULL;
}

/* NHIEM_VU_1: port server được truyền qua tham số dòng lệnh. */
static int parse_port(const char *text, unsigned short *port)
{
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value < 1 || value > 65535)
        return 0;
    *port = (unsigned short)value;
    return 1;
}

int main(int argc, char **argv)
{
    /* Cổng lắng nghe được truyền vào khi chạy mini_server. */
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned short port;
    if (!parse_port(argv[1], &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    /* NHIEM_VU_7: tránh SIGPIPE làm server chết khi client đột ngột mất. */
    signal(SIGPIPE, SIG_IGN);

    /* Tạo socket TCP, bật tái sử dụng cổng, rồi gắn địa chỉ và bắt đầu listen. */
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* NHIEM_VU_1: cho phép bind lại port nhanh sau lần chạy trước. */
    int reuse_address = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
               &reuse_address, sizeof(reuse_address));

    /* NHIEM_VU_1: GÁN địa chỉ và port, sau đó BIND/LISTEN. */
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr *)&address,
             sizeof(address)) < 0) {
        perror("bind");
        close(server_socket);
        return EXIT_FAILURE;
    }
    if (listen(server_socket, MAX_CLIENTS) < 0) {
        perror("listen");
        close(server_socket);
        return EXIT_FAILURE;
    }

    printf("mini_server listening on port %u\n", (unsigned int)port);

    /* NHIEM_VU_2: vòng lặp ACCEPT liên tục; mỗi client chạy pthread riêng. */
    while (1) {
        int client_socket = accept(server_socket, NULL, NULL);
        if (client_socket < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            break;
        }

        /* NHIEM_VU_2: kiểm tra giới hạn 32 kết nối trước khi tạo pthread. */
        pthread_mutex_lock(&client_mutex);
        if (active_clients >= MAX_CLIENTS) {
            pthread_mutex_unlock(&client_mutex);
            send_line(client_socket, "503 SERVER_BUSY\n");
            close(client_socket);
            continue;
        }
        active_clients++;
        pthread_mutex_unlock(&client_mutex);

        ClientArgument *argument = malloc(sizeof(*argument));
        if (argument == NULL) {
            perror("malloc");
            close(client_socket);
            pthread_mutex_lock(&client_mutex);
            active_clients--;
            pthread_mutex_unlock(&client_mutex);
            continue;
        }
        argument->socket_fd = client_socket;

        /* Thread detached để hệ điều hành tự thu hồi tài nguyên khi kết thúc. */
        pthread_attr_t attributes;
        pthread_t thread;
        int error = pthread_attr_init(&attributes);
        if (error == 0)
            error = pthread_attr_setdetachstate(
                &attributes, PTHREAD_CREATE_DETACHED);
        if (error == 0)
            error = pthread_create(&thread, &attributes,
                                   handle_client, argument);
        pthread_attr_destroy(&attributes);

        if (error != 0) {
            fprintf(stderr, "pthread: %s\n", strerror(error));
            free(argument);
            close(client_socket);
            pthread_mutex_lock(&client_mutex);
            active_clients--;
            pthread_mutex_unlock(&client_mutex);
        }
    }

    close(server_socket);
    return EXIT_SUCCESS;
}
