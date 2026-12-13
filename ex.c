#include <stdio.h>

int main()
{
    int x;

    printf("Nhap x: ");
    scanf("%d", &x);

    unsigned char *y = (unsigned char *)&x;

    for (size_t i = 0; i < sizeof(x); i++)
    {
        printf("%02X ", y[i]);
    }

    printf("\n");

    return 0;
}