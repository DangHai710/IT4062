#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <errno.h>

#define MAX_CLIENTS 10
int socket_mode = 1;

static void remove_client(int clients[], int *num_clients, int index)
{
    close(clients[index]);
    for (int i = index; i < *num_clients - 1; i++)
        clients[i] = clients[i + 1];
    clients[*num_clients - 1] = -1;
    (*num_clients)--;
}

static void send_text(int client, const char *text)
{
    send(client, text, strlen(text), MSG_NOSIGNAL);
}

int main()
{
    // khởi tạo socket
    int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == -1)
    {
        perror("socket() failed");
        exit(1);
    }
    // thiết lập địa chỉ server
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind() failed");
        exit(1);
    }
    char buffer[1024];
    if (listen(listener, 5) == -1)
    {
        perror("listen() failed");
        exit(1);
    }
    ioctl(listener, FIONBIO, &socket_mode);

    int clients[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;
    int num_clients = 0;
    // lắng nghe kết nối
    while (0 == 0)
    {
        int client = accept(listener, NULL, NULL);
        if (client != -1)
        {
            if (num_clients == MAX_CLIENTS)
            {
                send_text(client, "Server full\n");
                close(client);
            }
            else
            {
                printf("New client connected: %d\n", client);
                clients[num_clients++] = client;
                ioctl(client, FIONBIO, &socket_mode);
            }
        }
        for (int i = 0; i < num_clients; i++)
        {
            memset(buffer, 0, sizeof(buffer));
            int bytes_received = recv(clients[i], buffer, sizeof(buffer) - 1, 0);
            if (bytes_received > 0)
            {
                buffer[bytes_received] = '\0';
                buffer[strcspn(buffer, "\r\n")] = '\0';
                bytes_received = (int)strlen(buffer);
                printf("Received from client %d: %s\n", clients[i], buffer);

                if (strcmp(buffer, "/clients") == 0)
                {
                    char response[64];
                    snprintf(response, sizeof(response), "Clients connected: %d\n", num_clients);
                    send_text(clients[i], response);
                }
                else if (strcmp(buffer, "/quit") == 0)
                {
                    printf("Client %d requested disconnect\n", clients[i]);
                    remove_client(clients, &num_clients, i);
                    i--;
                }
                else
                {
                    for (int j = 0; j < num_clients; j++)
                    {
                        if (i != j)
                            send(clients[j], buffer, bytes_received, MSG_NOSIGNAL);
                    }
                }
            }
            else if (bytes_received == 0)
            {
                printf("Client %d disconnected\n", clients[i]);
                remove_client(clients, &num_clients, i);
                i--;
            }
            else if (errno != EAGAIN && errno != EWOULDBLOCK)
            {
                perror("recv");
                remove_client(clients, &num_clients, i);
                i--;
            }
        }
    }
}