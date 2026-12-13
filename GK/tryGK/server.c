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
#define ACCOUNT_COUNT 32
#define SLOT_COUNT 20
#define MAX_LINE 1024

/* Mỗi tài khoản chỉ được đăng nhập trên một client và giữ tối đa một chỗ. */
typedef struct {
    char username[16];
    char password[16];
    int active;
    int slot;
} Account;

typedef struct {
    int socket_fd;
} ClientArgument;

/* Trạng thái dùng chung: tài khoản, chủ của từng chỗ và số client kết nối. */
static Account accounts[ACCOUNT_COUNT];
static int slot_owners[SLOT_COUNT];
static int active_clients;
static pthread_mutex_t state_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Gửi hết buffer; vòng lặp xử lý trường hợp send() chỉ gửi một phần. */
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
/* Ghép byte thành một lệnh hoàn chỉnh; bỏ phần lệnh quá dài đến newline kế tiếp. */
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

static int parse_positive_integer(const char *text, int *value)
{
    /* Chỉ nhận số nguyên dương; giá trị lớn nhất hợp lệ sẽ được kiểm tra thêm. */
    char *end = NULL;
    errno = 0;
    long parsed = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        parsed < 1 || parsed > INT_MAX) {
        return 0;
    }
    *value = (int)parsed;
    return 1;
}

static int send_slot_list(int socket_fd)
{
    int owners[SLOT_COUNT];

    /* Chụp trạng thái các chỗ trong vùng khóa để danh sách nhất quán. */
    pthread_mutex_lock(&state_mutex);
    memcpy(owners, slot_owners, sizeof(owners));
    pthread_mutex_unlock(&state_mutex);

    if (send_line(socket_fd, "200 OK\n") < 0) {
        return -1;
    }
    /* Gửi 20 dòng số chỗ/trạng thái, sau đó gửi END để client biết đã xong. */
    for (int index = 0; index < SLOT_COUNT; index++) {
        char response[64];
        int length = snprintf(response, sizeof(response), "%d %s\n",
                              index + 1,
                              owners[index] == -1 ? "FREE" : "OCCUPIED");
        if (length < 0 || (size_t)length >= sizeof(response) ||
            send_all(socket_fd, response, (size_t)length) < 0) {
            return -1;
        }
    }
    return send_line(socket_fd, "END\n");
}

static int parse_command(char *line, char *tokens[], int capacity)
{
    /* Tách dòng thành các token; trả số token thực tế để phát hiện thừa tham số. */
    int count = 0;
    char *save_pointer = NULL;
    for (char *token = strtok_r(line, " \t", &save_pointer);
         token != NULL;
         token = strtok_r(NULL, " \t", &save_pointer)) {
        if (count < capacity) {
            tokens[count] = token;
        }
        count++;
    }
    return count;
}

static void release_account(int account_index)
{
    if (account_index < 0) {
        return;
    }
    /* Giải phóng cả chỗ đỗ lẫn trạng thái đăng nhập khi client rời đi. */
    pthread_mutex_lock(&state_mutex);
    Account *account = &accounts[account_index];
    if (account->slot != 0) {
        slot_owners[account->slot - 1] = -1;
        account->slot = 0;
    }
    account->active = 0;
    pthread_mutex_unlock(&state_mutex);
}

static void *handle_client(void *argument)
{
    /* Mỗi thread xử lý tuần tự lệnh của một client, giữ account index riêng. */
    ClientArgument *client_argument = argument;
    int socket_fd = client_argument->socket_fd;
    free(client_argument);

    int logged_in_account = -1;
    char line[MAX_LINE];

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

        /* Phân tích cú pháp trước khi dispatch lệnh; từ chối số token không hợp lệ. */
        char *tokens[4];
        int token_count = parse_command(line, tokens, 4);
        if (token_count < 1 || token_count > 3) {
            if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                break;
            }
            continue;
        }

        if (strcmp(tokens[0], "LOGIN") == 0) {
            /* Xác thực username/password và khóa tài khoản để chống đăng nhập trùng. */
            if (token_count != 3) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
                continue;
            }
            if (logged_in_account >= 0) {
                if (send_line(socket_fd, "409 CONFLICT\n") < 0) {
                    break;
                }
                continue;
            }

            int account_index = -1;
            for (int index = 0; index < ACCOUNT_COUNT; index++) {
                if (strcmp(tokens[1], accounts[index].username) == 0 &&
                    strcmp(tokens[2], accounts[index].password) == 0) {
                    account_index = index;
                    break;
                }
            }
            if (account_index < 0) {
                if (send_line(socket_fd, "401 UNAUTHORIZED\n") < 0) {
                    break;
                }
                continue;
            }

            pthread_mutex_lock(&state_mutex);
            if (accounts[account_index].active) {
                pthread_mutex_unlock(&state_mutex);
                if (send_line(socket_fd, "409 CONFLICT\n") < 0) {
                    break;
                }
                continue;
            }
            accounts[account_index].active = 1;
            logged_in_account = account_index;
            pthread_mutex_unlock(&state_mutex);

            if (send_line(socket_fd, "200 OK\n") < 0) {
                break;
            }
        } else if (strcmp(tokens[0], "QUIT") == 0) {
            /* QUIT hợp lệ trả OK; phần cleanup sẽ giải phóng tài khoản/chỗ. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
                continue;
            }
            if (send_line(socket_fd, "200 OK\n") < 0) {
                break;
            }
            break;
        } else if (strcmp(tokens[0], "LIST") == 0) {
            /* Chỉ phiên đã đăng nhập mới được xem trạng thái bãi xe. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (logged_in_account < 0) {
                if (send_line(socket_fd, "401 UNAUTHORIZED\n") < 0) {
                    break;
                }
            } else if (send_slot_list(socket_fd) < 0) {
                break;
            }
        } else if (strcmp(tokens[0], "MY_SLOT") == 0) {
            /* Đọc chỗ gắn với tài khoản; NONE nghĩa là tài khoản chưa đỗ xe. */
            if (token_count != 1) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (logged_in_account < 0) {
                if (send_line(socket_fd, "401 UNAUTHORIZED\n") < 0) {
                    break;
                }
            } else {
                char response[64];
                pthread_mutex_lock(&state_mutex);
                int slot = accounts[logged_in_account].slot;
                pthread_mutex_unlock(&state_mutex);
                if (slot == 0) {
                    snprintf(response, sizeof(response), "200 OK NONE\n");
                } else {
                    snprintf(response, sizeof(response), "200 OK %d\n", slot);
                }
                if (send_line(socket_fd, response) < 0) {
                    break;
                }
            }
        } else if (strcmp(tokens[0], "PARK") == 0 ||
                   strcmp(tokens[0], "LEAVE") == 0) {
            /* PARK/LEAVE chỉ nhận số chỗ trong phạm vi 1..20. */
            int slot;
            if (token_count != 2 || !parse_positive_integer(tokens[1], &slot) ||
                slot > SLOT_COUNT) {
                if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
                    break;
                }
            } else if (logged_in_account < 0) {
                if (send_line(socket_fd, "401 UNAUTHORIZED\n") < 0) {
                    break;
                }
            } else {
                int success = 0;
                /* Kiểm tra và đổi chủ chỗ trong cùng một khóa để loại trừ race. */
                pthread_mutex_lock(&state_mutex);
                Account *account = &accounts[logged_in_account];
                if (strcmp(tokens[0], "PARK") == 0) {
                    if (account->slot == 0 && slot_owners[slot - 1] == -1) {
                        account->slot = slot;
                        slot_owners[slot - 1] = logged_in_account;
                        success = 1;
                    }
                } else if (account->slot == slot &&
                           slot_owners[slot - 1] == logged_in_account) {
                    account->slot = 0;
                    slot_owners[slot - 1] = -1;
                    success = 1;
                }
                pthread_mutex_unlock(&state_mutex);

                if (send_line(socket_fd, success ? "200 OK\n" : "409 CONFLICT\n") < 0) {
                    break;
                }
            }
        } else if (send_line(socket_fd, "400 BAD_REQUEST\n") < 0) {
            break;
        }
    }

    /* Đóng kết nối và thu hồi trạng thái kể cả khi client mất mạng đột ngột. */
    release_account(logged_in_account);
    close(socket_fd);
    pthread_mutex_lock(&state_mutex);
    active_clients--;
    pthread_mutex_unlock(&state_mutex);
    return NULL;
}

static int parse_port(const char *text, unsigned short *port)
{
    /* Chuyển tham số port sang số và kiểm tra miền port TCP hợp lệ. */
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
    /* Server nhận port từ tham số dòng lệnh. */
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned short port;
    if (!parse_port(argv[1], &port)) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    /* Tạo sẵn 32 cặp thông tin đăng nhập userNN/passNN trong bộ nhớ. */
    for (int index = 0; index < ACCOUNT_COUNT; index++) {
        snprintf(accounts[index].username, sizeof(accounts[index].username),
                 "user%02d", index + 1);
        snprintf(accounts[index].password, sizeof(accounts[index].password),
                 "pass%02d", index + 1);
    }
    for (int index = 0; index < SLOT_COUNT; index++) {
        slot_owners[index] = -1;
    }

    /* Khởi tạo các chỗ là trống và tránh SIGPIPE kết thúc server khi send lỗi. */
    signal(SIGPIPE, SIG_IGN);
    /* Tạo TCP socket, bật tái sử dụng cổng, bind địa chỉ và bắt đầu listen. */
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int reuse_address = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                   &reuse_address, sizeof(reuse_address)) < 0) {
        perror("setsockopt");
        close(server_socket);
        return EXIT_FAILURE;
    }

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

    printf("Parking server listening on port %u\n", (unsigned int)port);
    for (;;) {
        /* Chờ kết nối mới; thread riêng sẽ xử lý từng client được accept. */
        int client_socket = accept(server_socket, NULL, NULL);
        if (client_socket < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            close(server_socket);
            return EXIT_FAILURE;
        }

        /* Bộ đếm được khóa chung; từ chối kết nối nếu đã đủ 32 client. */
        pthread_mutex_lock(&state_mutex);
        if (active_clients >= MAX_CLIENTS) {
            pthread_mutex_unlock(&state_mutex);
            send_line(client_socket, "503 SERVER_BUSY\n");
            close(client_socket);
            continue;
        }
        active_clients++;
        pthread_mutex_unlock(&state_mutex);

        ClientArgument *argument = malloc(sizeof(*argument));
        if (argument == NULL) {
            perror("malloc");
            close(client_socket);
            pthread_mutex_lock(&state_mutex);
            active_clients--;
            pthread_mutex_unlock(&state_mutex);
            continue;
        }
        argument->socket_fd = client_socket;

        /* Tạo detached thread để xử lý client mà không cần join thủ công. */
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
            pthread_mutex_lock(&state_mutex);
            active_clients--;
            pthread_mutex_unlock(&state_mutex);
        }
    }
}
