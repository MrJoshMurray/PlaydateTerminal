#!/usr/bin/env python3
"""
Interactive VT100 Test Server for Playdate Terminal Client
Tests ANSI escape sequences, SGR styles, cursor positioning, and full-screen menu.
"""

import socket
import time

def main():
    port = 2323
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('0.0.0.0', port))
    server.listen(1)
    print(f"[VT100 Test] Server listening on port {port}...")

    try:
        while True:
            client, addr = server.accept()
            print(f"[VT100 Test] Connected to {addr}")

            # Clear screen and move cursor to top-left
            client.sendall(b"\x1b[2J\x1b[H")

            test_screen = (
                "\x1b[1;33m========================================\x1b[0m\r\n"
                "\x1b[1;36m       PLAYDATE ANSI / VT100 TEST       \x1b[0m\r\n"
                "\x1b[1;33m========================================\x1b[0m\r\n"
                "Styles:\r\n"
                "  Normal text\r\n"
                "  \x1b[1mBold text\x1b[0m\r\n"
                "  \x1b[7mInverse / Highlight text\x1b[0m\r\n"
                "  \x1b[4mUnderlined text\x1b[0m\r\n"
                "\r\n"
                "Cursor position test:\r\n"
                "\x1b[12;5H[Col 5, Row 12]\x1b[14;1H"
                "Type commands or press keys:\r\n"
                "  1 - Redraw screen\r\n"
                "  2 - Counter animation\r\n"
                "  q - Quit\r\n\r\n"
                "> "
            )
            client.sendall(test_screen.encode('utf-8'))

            buf = ""
            while True:
                data = client.recv(1024)
                if not data:
                    break
                text = data.decode('utf-8', errors='replace')
                for ch in text:
                    if ch == '1':
                        client.sendall(b"\x1b[2J\x1b[H" + test_screen.encode('utf-8'))
                    elif ch == '2':
                        for count in range(1, 6):
                            client.sendall(f"\r\n\x1b[1;32mCounter: {count}/5\x1b[0m".encode('utf-8'))
                            time.sleep(0.3)
                        client.sendall(b"\r\n> ")
                    elif ch == 'q':
                        client.sendall(b"\r\n\x1b[1;31mDisconnecting... Bye!\x1b[0m\r\n")
                        break
                    elif ch == '\r' or ch == '\n':
                        client.sendall(b"\r\n> ")
                    else:
                        client.sendall(ch.encode('utf-8'))

            client.close()
            print(f"[VT100 Test] Disconnected {addr}")

    except KeyboardInterrupt:
        print("\n[VT100 Test] Server stopped.")
    finally:
        server.close()

if __name__ == "__main__":
    main()
