#define _POSIX_C_SOURCE 200809L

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

/* Thông tin một mặt hàng được server lưu trong bộ nhớ. */
typedef struct {
    char id[4];
    char name[16];
    long long price;
    int stock;
} Product;

typedef struct {
    int socket_fd;
} ClientArgument;

/* Dữ liệu mẫu của đề; mọi thao tác thay đổi tồn kho cần khóa inventory_mutex. */
static Product products[PRODUCT_COUNT] = {
    {"P01", "Mouse", 100000, 10},
    {"P02", "Keyboard", 200000, 20},
    {"P03", "Monitor", 2000000, 5}
};

static int active_clients;
static pthread_mutex_t client_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t inventory_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Gửi toàn bộ buffer vì send() có thể chỉ gửi được một phần dữ liệu. */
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

static int send_line(int socket_fd, const char *line)
{
    return send_all(socket_fd, line, strlen(line));
}

/* Returns 1 for a complete line, 0 for EOF/error, and -1 for an overlong line. */
/* Đọc từng byte đến newline để tách đúng lệnh dù TCP chia/gộp gói tùy ý. */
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

static int valid_account(const char *username)
{
    /* Tạo lần lượt user01..user32 để đối chiếu với tên đăng nhập được gửi lên. */
    char expected[8];
    for (int number = 1; number <= 32; number++) {
        snprintf(expected, sizeof(expected), "user%02d", number);
        if (strcmp(username, expected) == 0) {
            return 1;
        }
    }
    return 0;
}

static int parse_quantity(const char *text, int *quantity)
{
    /* strtol giúp phát hiện chuỗi không phải số, số ngoài miền hoặc bị tràn. */
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value <= 0 || value > INT_MAX) {
        return 0;
    }
    *quantity = (int)value;
    return 1;
}

static int find_product(const char *product_id)
{
    /* Trả về chỉ số trong mảng; -1 nghĩa là mã sản phẩm không tồn tại. */
    for (int index = 0; index < PRODUCT_COUNT; index++) {
        if (strcmp(products[index].id, product_id) == 0) {
            return index;
        }
    }
    return -1;
}

static int send_product_list(int socket_fd)
{
    Product snapshot[PRODUCT_COUNT];
    /* Sao chép dữ liệu khi đang khóa, rồi nhả khóa trước khi gửi qua mạng. */
    pthread_mutex_lock(&inventory_mutex);
    memcpy(snapshot, products, sizeof(snapshot));
    pthread_mutex_unlock(&inventory_mutex);

    if (send_line(socket_fd, "200 OK\n") < 0) {
        return -1;
    }
    for (int index = 0; index < PRODUCT_COUNT; index++) {
        char response[MAX_LINE];
        int length = snprintf(response, sizeof(response), "%s|%s|%lld|%d\n",
                              snapshot[index].id, snapshot[index].name,
                              snapshot[index].price, snapshot[index].stock);
        if (length < 0 || (size_t)length >= sizeof(response) ||
            send_all(socket_fd, response, (size_t)length) < 0) {
            return -1;
        }
    }
    return send_line(socket_fd, "END\n");
}

static void *handle_client(void *argument)
{
    /* Mỗi thread sở hữu socket của một client và trạng thái đăng nhập riêng. */
    ClientArgument *client_argument = argument;
    int socket_fd = client_argument->socket_fd;
    free(client_argument);

    char username[32] = "";
    char line[MAX_LINE];
    /* Báo kết nối thành công trước khi bắt đầu nhận lệnh. */
    if (send_line(socket_fd, "200 OK\n") < 0) {
        goto cleanup;
    }

    for (;;) {
        int line_status = receive_line(socket_fd, line);
        if (line_status == 0) {
            break;
        }
        if (line_status < 0) {
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                break;
            }
            continue;
        }

        /* Tách lệnh và tham số theo khoảng trắng/tab để xử lý từng giao thức. */
        char *tokens[4];
        int token_count = 0;
        char *save_pointer = NULL;
        for (char *token = strtok_r(line, " \t", &save_pointer);
             token != NULL;
             token = strtok_r(NULL, " \t", &save_pointer)) {
            if (token_count < 4) {
                tokens[token_count] = token;
            }
            token_count++;
        }

        if (token_count == 0 || token_count > 3) {
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                break;
            }
            continue;
        }

        if (strcmp(tokens[0], "LOGIN") == 0) {
            /* LOGIN chỉ kiểm tra tài khoản mẫu và ghi username vào phiên này. */
            if (token_count != 2) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (!valid_account(tokens[1])) {
                if (send_line(socket_fd, "403 INVALID_ACCOUNT\n") < 0) {
                    break;
                }
            } else {
                snprintf(username, sizeof(username), "%s", tokens[1]);
                if (send_line(socket_fd, "200 OK\n") < 0) {
                    break;
                }
            }
        } else if (strcmp(tokens[0], "LIST") == 0) {
            /* LIST cần đăng nhập; danh sách được gửi thành nhiều dòng đến END. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (username[0] == '\0') {
                if (send_line(socket_fd, "401 NOT_LOGGED_IN\n") < 0) {
                    break;
                }
            } else if (send_product_list(socket_fd) < 0) {
                break;
            }
        } else if (strcmp(tokens[0], "ORDER") == 0) {
            /* ORDER kiểm tra cú pháp, đăng nhập, mã hàng và tồn kho trước khi trừ. */
            int quantity;
            if (token_count != 3 || !parse_quantity(tokens[2], &quantity)) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (username[0] == '\0') {
                if (send_line(socket_fd, "401 NOT_LOGGED_IN\n") < 0) {
                    break;
                }
            } else {
                int product_index = find_product(tokens[1]);
                if (product_index < 0) {
                    if (send_line(socket_fd, "404 PRODUCT_NOT_FOUND\n") < 0) {
                        break;
                    }
                } else {
                    char response[64];
                    pthread_mutex_lock(&inventory_mutex);
                    if (products[product_index].stock < quantity) {
                        pthread_mutex_unlock(&inventory_mutex);
                        if (send_line(socket_fd, "409 INSUFFICIENT_STOCK\n") < 0) {
                            break;
                        }
                    } else {
                        products[product_index].stock -= quantity;
                        long long total = products[product_index].price * quantity;
                        pthread_mutex_unlock(&inventory_mutex);
                        snprintf(response, sizeof(response), "200 OK %lld\n", total);
                        if (send_line(socket_fd, response) < 0) {
                            break;
                        }
                    }
                }
            }
        } else if (strcmp(tokens[0], "QUIT") == 0) {
            /* QUIT trả phản hồi thành công rồi thoát vòng lặp để đóng kết nối. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else {
                send_line(socket_fd, "200 OK\n");
                break;
            }
        } else if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
            break;
        }
    }

cleanup:
    /* Dọn socket và cập nhật số client kể cả khi kết nối bị ngắt bất ngờ. */
    close(socket_fd);
    pthread_mutex_lock(&client_mutex);
    active_clients--;
    pthread_mutex_unlock(&client_mutex);
    return NULL;
}

static int parse_port(const char *text, unsigned short *port)
{
    /* Port TCP hợp lệ nằm trong khoảng 1..65535. */
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 1 || value > 65535) {
        return 0;
    }
    *port = (unsigned short)value;
    return 1;
}

int main(int argc, char **argv)
{
    /* Server nhận đúng một tham số: cổng cần lắng nghe. */
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned short port;
    if (!parse_port(argv[1], &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    /* Bỏ qua SIGPIPE để send() báo lỗi thay vì làm server bị dừng đột ngột. */
    signal(SIGPIPE, SIG_IGN);
    /* Tạo socket IPv4/TCP để nhận các kết nối từ client. */
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Cho phép khởi động lại server trên cùng cổng sau khi tiến trình cũ dừng. */
    int reuse_address = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                   &reuse_address, sizeof(reuse_address)) < 0) {
        perror("setsockopt");
        close(server_socket);
        return EXIT_FAILURE;
    }

    /* Lắng nghe trên mọi địa chỉ IPv4 của máy tại port được truyền vào. */
    struct sockaddr_in server_address;
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr *)&server_address,
             sizeof(server_address)) < 0) {
        perror("bind");
        close(server_socket);
        return EXIT_FAILURE;
    }
    if (listen(server_socket, MAX_CLIENTS) < 0) {
        perror("listen");
        close(server_socket);
        return EXIT_FAILURE;
    }

    printf("TCP order server listening on port %u\n", (unsigned int)port);
    for (;;) {
        /* accept() chờ client; mỗi kết nối hợp lệ sẽ được giao cho thread riêng. */
        int client_socket = accept(server_socket, NULL, NULL);
        if (client_socket < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            close(server_socket);
            return EXIT_FAILURE;
        }

        /* Kiểm tra/tăng bộ đếm trong vùng khóa để không nhận quá 32 client. */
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

        /* Thread detached tự thu hồi tài nguyên sau khi xử lý xong client. */
        pthread_attr_t attributes;
        int thread_error = pthread_attr_init(&attributes);
        if (thread_error == 0) {
            thread_error = pthread_attr_setdetachstate(
                &attributes, PTHREAD_CREATE_DETACHED);
            if (thread_error == 0) {
                pthread_t thread;
                thread_error = pthread_create(&thread, &attributes,
                                              handle_client, argument);
            }
            pthread_attr_destroy(&attributes);
        }
        if (thread_error != 0) {
            fprintf(stderr, "pthread: %s\n", strerror(thread_error));
            free(argument);
            close(client_socket);
            pthread_mutex_lock(&client_mutex);
            active_clients--;
            pthread_mutex_unlock(&client_mutex);
        }
    }
}
