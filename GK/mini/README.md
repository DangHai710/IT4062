# Mini TCP - bộ khung chung để làm bài thi

Thư mục này tách từng phần trong bài TCP thành khối có thể copy/sửa nhanh.
Tên biến, dữ liệu, lệnh và phản hồi trong file server được viết theo đề thi
đặt hàng để bạn xem luồng hoạt động từ đầu đến cuối.

## Chú thích theo nhiệm vụ

- `NHIEM_VU_1`: tạo socket TCP.
- `NHIEM_VU_2`: ép cổng/kết nối và giới hạn 32 client.
- `NHIEM_VU_3`: đọc đúng từng dòng ứng dụng bằng `\n`.
- `NHIEM_VU_4`: duy trì trạng thái đăng nhập riêng của từng socket.
- `NHIEM_VU_5`: xử lý `LOGIN`, `LIST`, `ORDER`, `QUIT`.
- `NHIEM_VU_6`: giữ dữ liệu chung nhất quán bằng mutex.
- `NHIEM_VU_7`: xử lý lỗi, ngắt kết nối và giải phóng tài nguyên.
- `NHIEM_VU_8`: client nhập lệnh, gửi đầy đủ và nhận phản hồi.

## Biên dịch

```bash
cd /mnt/c/IT4062/GK/mini
make
```

## Chạy

Terminal 1:

```bash
./mini_server 8888
```

Terminal 2:

```bash
./mini_client 127.0.0.1 8888
```

Nhập:

```text
LOGIN user01
LIST
ORDER P01 2
QUIT
```
