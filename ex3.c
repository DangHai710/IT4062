#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main()
{
    float* a = NULL;
    float x = 0;
    int n = 0;

    do
    {
        scanf("%f", &x);

        if (x != 0)
        {
            a = realloc(a, (n + 1) * sizeof(float));
            *(a + n) = x;
            n++;
        }

    } while (x != 0);

    // TODO 1: Tạo mảng b có cùng kích thước với a
    float* b = malloc(n * sizeof(float));

    // TODO 2: Đưa toàn bộ dữ liệu của b về 0
    memset(b, 0, n * sizeof(float));

    // TODO 3: Copy dữ liệu từ a sang b
    memcpy(b, a, n * sizeof(float));

    // TODO 4: In các phần tử của b
    for (int i = 0; i < n; i++)
    {
        printf("%g ", *(b + i));
    }

    printf("\n");

    free(a);
    free(b);

    return 0;
}