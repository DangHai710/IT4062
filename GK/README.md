# Lời giải đề thi thử TCP Socket

## Biên dịch

Dung `Makefile`:

```bash
make
```

Hoặc biên dịch trực tiếp:

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -pthread server.c -o server
gcc -std=c11 -Wall -Wextra -Wpedantic client.c -o client
```

Chạy kiểm thử tự động:

```bash
make test
```

## Chạy thử

Mở hai terminal trong thư mục `GK`:

```bash
./server 8888
```

```bash
./client 127.0.0.1 8888
```

Sau khi kết nối, nhập từng lệnh giao thức, ví dụ:

```text
LOGIN user01
LIST
ORDER P01 2
QUIT
```

Server dùng một pthread cho mỗi kết nối, từ chối kết nối thứ 33 bằng
`503 SERVER_BUSY`, và khóa dữ liệu tồn kho khi đọc/cập nhật. Client và server
đọc từng dòng đến `\n`, nên xử lý được dữ liệu TCP đến phân mảnh hoặc gộp.
