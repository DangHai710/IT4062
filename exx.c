#include <arpa/inet.h>
#include <netdb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void print_ipv4(const struct sockaddr_in *addr)
{
	char ip[INET_ADDRSTRLEN];
	const unsigned char *bytes = (const unsigned char *)&addr->sin_addr;

	if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip)) == NULL)
	{
		perror("inet_ntop");
		return;
	}

	printf("IPv4 IP           : %s\n", ip);
    
	printf("Port              : %u\n", (unsigned int)ntohs(addr->sin_port));
	printf("IP bytes          : %u %u %u %u\n",
		   (unsigned int)bytes[0],
		   (unsigned int)bytes[1],
		   (unsigned int)bytes[2],
		   (unsigned int)bytes[3]);

	printf("Network value     : 0x%08x\n", (unsigned int)addr->sin_addr.s_addr);

	printf("Host value        : 0x%08x\n",
		   (unsigned int)ntohl(addr->sin_addr.s_addr));
	printf("htonl(host value) : 0x%08x\n",
		   (unsigned int)htonl(ntohl(addr->sin_addr.s_addr)));
}

static void print_ipv6(const struct sockaddr_in6 *addr)
{
	char ip[INET6_ADDRSTRLEN];

	if (inet_ntop(AF_INET6, &addr->sin6_addr, ip, sizeof(ip)) == NULL)
	{
		perror("inet_ntop");
		return;
	}

	printf("IPv6 IP           : %s\n", ip);
	printf("Port              : %u\n", (unsigned int)ntohs(addr->sin6_port));
}

static void print_test_address(void)
{
	struct sockaddr_in test_addr;
	char ip[INET_ADDRSTRLEN];

	memset(&test_addr, 0, sizeof(test_addr));
	test_addr.sin_family = AF_INET;

	if (inet_pton(AF_INET, "192.168.1.10", &test_addr.sin_addr) != 1)
	{
		fprintf(stderr, "inet_pton failed for test address\n");
		return;
	}

	test_addr.sin_port = htons(5555);

	if (inet_ntop(AF_INET, &test_addr.sin_addr, ip, sizeof(ip)) == NULL)
	{
		perror("inet_ntop");
		return;
	}

	printf("Test sockaddr_in: IP   : %s Port : %u\n",
		   ip,
		   (unsigned int)ntohs(test_addr.sin_port));
}

int main(int argc, char *argv[])
{
	struct addrinfo hints;
	struct addrinfo *result = NULL;
	struct addrinfo *current;
	int ret;

	if (argc != 2)
	{
		fprintf(stderr, "Usage: %s <domain>\n", argv[0]);
		return 1;
	}

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;

	ret = getaddrinfo(argv[1], "http", &hints, &result);
	if (ret != 0)
	{
		fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(ret));
		return 1;
	}

	printf("Domain: %s\n", argv[1]);

	for (current = result; current != NULL; current = current->ai_next)
	{
		if (current->ai_family == AF_INET)
		{
			print_ipv4((const struct sockaddr_in *)current->ai_addr);
		}
		else if (current->ai_family == AF_INET6)
		{
			print_ipv6((const struct sockaddr_in6 *)current->ai_addr);
		}
	}

	freeaddrinfo(result);
	print_test_address();
	return 0;
}
