#include <stdio.h>
#include <math.h>
#include <stdbool.h>

// Hàm tính luỹ thừa cơ bản bằng vòng lặp
double tinhLuyThua(double coSo, int soMu) {
    double res = 1.0;
    int exp = soMu >= 0 ? soMu : -soMu;

    for (int i = 0; i < exp; i++) {
        res *= coSo;
    }

    if (soMu < 0) {
        return 1.0 / res;
    }
    return res;
}

// Hàm tính toán chính
bool thucHienPhepTinh(double a, double b, char op, double *ketQua) {
    switch (op) {
        case '+':
            *ketQua = a + b;
            return true;
        case '-':
            *ketQua = a - b;
            return true;
        case '*':
            *ketQua = a * b;
            return true;
        case '/':
            if (b == 0.0) {
                return false; // Lỗi chia cho 0
            }
            *ketQua = a / b;
            return true;
        case '%':
            // Chia lấy dư yêu cầu số nguyên
            if ((int)b == 0) {
                return false;
            }
            *ketQua = (int)a % (int)b;
            return true;
        case '^':
            *ketQua = tinhLuyThua(a, (int)b);
            return true;
        default:
            return false;
    }
}

int main() {
    double a, b, ketQua;
    char op;

    printf("=== MAY TINH MINI (DEBUG TEST) ===\n");
    printf("Cac phep tinh ho tro: +, -, *, /, %% (mod), ^ (luy thua)\n");
    printf("Nhap bieu thuc (Vi du: 2.5 * 4 hoac 2 ^ 3): ");

    if (scanf("%lf %c %lf", &a, &op, &b) != 3) {
        printf("Loi: Cu phap nhap vao khong dung!\n");
        return 1;
    }

    bool hopLe = thucHienPhepTinh(a, b, op, &ketQua);

    if (hopLe) {
        printf("-> Ket qua: %lf %c %lf = %.4lf\n", a, op, b, ketQua);
    } else {
        printf("-> Loi: Phep tinh khong hop le hoac chia cho 0!\n");
    }

    return 0;
}