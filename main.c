#include <stdio.h>

long long tinhGiaiThua(int n) {
    if (n < 0) return -1;
    long long ketQua = 1;
    for (int i = 1; i <= n; i++) {
        ketQua *= i;
    }
    return ketQua;
}

int main() {
    int n;
    printf("Nhap vao mot so nguyen duong: ");
    if (scanf("%d", &n) != 1 || n < 0) {
        printf("Gia tri khong hop le!\n");
        return 1;
    }

    printf("Giai thua cua %d la: %lld\n", n, tinhGiaiThua(n));
    return 0;
}