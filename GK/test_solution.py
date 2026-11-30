import socket
import subprocess
import threading
import time

PORT = 18889


def recv_line(sock):
    data = bytearray()
    while not data.endswith(b"\n"):
        chunk = sock.recv(1)
        if not chunk:
            break
        data.extend(chunk)
    return bytes(data).decode("utf-8").rstrip("\r\n")


server = subprocess.Popen(
    ["./server", str(PORT)],
    stdout=subprocess.PIPE,
    stderr=subprocess.PIPE,
    text=True,
)
time.sleep(0.2)

try:
    # Basic protocol and LOGIN/LIST/ORDER/QUIT.
    sock = socket.create_connection(("127.0.0.1", PORT))
    assert recv_line(sock) == "200 OK"
    sock.sendall(b"LOGIN invalid\n")
    assert recv_line(sock) == "403 INVALID_ACCOUNT"
    sock.sendall(b"LIST\n")
    assert recv_line(sock) == "401 NOT_LOGGED_IN"
    sock.sendall(b"LOGIN user01\n")
    assert recv_line(sock) == "200 OK"
    sock.sendall(b"LIST\n")
    assert recv_line(sock) == "200 OK"
    lines = [recv_line(sock) for _ in range(4)]
    assert lines == [
        "P01|Mouse|100000|10",
        "P02|Keyboard|200000|20",
        "P03|Monitor|2000000|5",
        "END",
    ]
    sock.sendall(b"ORDER P01 2\n")
    assert recv_line(sock) == "200 OK 200000"
    sock.sendall(b"ORDER P01 9\n")
    assert recv_line(sock) == "409 INSUFFICIENT_STOCK"
    sock.sendall(b"ORDER XX1 1\n")
    assert recv_line(sock) == "404 PRODUCT_NOT_FOUND"
    sock.sendall(b"ORDER P01 nope\n")
    assert recv_line(sock) == "400 BAD_REQUEST"
    sock.sendall(b"UNKNOWN\n")
    assert recv_line(sock) == "400 BAD_REQUEST"
    sock.sendall(b"QUIT\n")
    assert recv_line(sock) == "200 OK"
    sock.close()

    # gộp và phân mảnh lệnh TCP
    sock = socket.create_connection(("127.0.0.1", PORT))
    assert recv_line(sock) == "200 OK"
    sock.sendall(b"LOG")
    time.sleep(0.02)
    sock.sendall(b"IN user02\nLIST\n")
    assert recv_line(sock) == "200 OK"
    assert recv_line(sock) == "200 OK"
    for _ in range(4):
        recv_line(sock)
    sock.close()

    # 20 concurrent ORDER P03 1: exactly five requests may succeed.
    barrier = threading.Barrier(20)
    results = []
    result_lock = threading.Lock()

    def concurrent_order():
        connection = socket.create_connection(("127.0.0.1", PORT))
        assert recv_line(connection) == "200 OK"
        connection.sendall(b"LOGIN user03\n")
        assert recv_line(connection) == "200 OK"
        barrier.wait()
        connection.sendall(b"ORDER P03 1\n")
        response = recv_line(connection)
        with result_lock:
            results.append(response)
        connection.sendall(b"QUIT\n")
        assert recv_line(connection) == "200 OK"
        connection.close()

    workers = [threading.Thread(target=concurrent_order) for _ in range(20)]
    for worker in workers:
        worker.start()
    for worker in workers:
        worker.join()

    success_count = sum(response.startswith("200 OK ") for response in results)
    insufficient_count = results.count("409 INSUFFICIENT_STOCK")
    assert success_count == 5, results
    assert insufficient_count == 15, results

    # 32 concurrent connections are accepted, and the 33rd is rejected.
    connections = []
    for _ in range(32):
        connection = socket.create_connection(("127.0.0.1", PORT))
        assert recv_line(connection) == "200 OK"
        connections.append(connection)
    busy = socket.create_connection(("127.0.0.1", PORT))
    assert recv_line(busy) == "503 SERVER_BUSY"
    busy.close()
    for connection in connections:
        connection.sendall(b"QUIT\n")
        assert recv_line(connection) == "200 OK"
        connection.close()

    print("PASS: protocol, stock, fragmentation/coalescing, 32-client limit")
finally:
    server.terminate()
    server.wait(timeout=3)
