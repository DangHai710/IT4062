#include <stdio.h>

int main()
{
    char a[10] = {'I', 'T', '4', '0', '6', '2', '\0'};

    char *p = &a[0];

    // TODO 1: In giá trị int của từng ký tự bằng con trỏ
    for (p = a; *p != '\0'; p++)
    {
        printf("%d ", (unsigned char)*p);
    }
    printf("\n");

    // TODO 2: Đổi IT4062 -> IT4060 bằng con trỏ
    *(a + 5) = '0';
    printf("%s\n", a);

    return 0;
}