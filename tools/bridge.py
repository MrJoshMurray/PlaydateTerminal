#!/usr/bin/env python3
"""
Playdate Terminal Local TCP Bridge Helper
Provides a local TCP bridge / proxy or echo test server for Playdate simulator & device testing.

Usage:
  python3 tools/bridge.py --mode echo --port 23
  python3 tools/bridge.py --mode proxy --port 2323 --target telehack.com:23
"""

import socket
import select
import sys
import argparse

def run_echo_server(port):
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('0.0.0.0', port))
    server.listen(5)
    print(f"[Bridge] Echo server listening on port {port}...")

    banner = (
        "\r\n"
        "\x1b[1;33m========================================\x1b[0m\r\n"
        "\x1b[1;36m  PLAYDATE TERMINAL TEST SERVER\x1b[0m\r\n"
        "\x1b[1;33m========================================\x1b[0m\r\n"
        "Welcome to Playdate Terminal client test!\r\n"
        "Type anything and press Enter to echo back.\r\n"
        "Type 'quit' to exit.\r\n\r\n"
        "playdate-terminal> "
    )

    try:
        while True:
            client, addr = server.accept()
            print(f"[Bridge] Client connected from {addr}")
            client.sendall(banner.encode('utf-8'))

            buf = ""
            while True:
                data = client.recv(1024)
                if not data:
                    break
                text = data.decode('utf-8', errors='replace')
                print(f"[Recv] {repr(text)}")

                if '\r' in text or '\n' in text:
                    line = buf + text
                    buf = ""
                    if 'quit' in line.lower():
                        client.sendall(b"\r\nGoodbye!\r\n")
                        break
                    response = f"\r\nEcho: {line.strip()}\r\nplaydate-telnet> "
                    client.sendall(response.encode('utf-8'))
                else:
                    buf += text
                    client.sendall(text.encode('utf-8')) # Local echo

            client.close()
            print(f"[Bridge] Client {addr} disconnected.")
    except KeyboardInterrupt:
        print("\n[Bridge] Server stopped.")
    finally:
        server.close()

def run_proxy_server(port, target_host, target_port):
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('0.0.0.0', port))
    server.listen(5)
    print(f"[Bridge] TCP Proxy listening on port {port} -> {target_host}:{target_port}...")

    try:
        while True:
            client_sock, addr = server.accept()
            print(f"[Proxy] Connection from {addr}")

            try:
                target_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                target_sock.connect((target_host, target_port))
            except Exception as e:
                print(f"[Proxy] Failed to connect to target {target_host}:{target_port}: {e}")
                client_sock.close()
                continue

            sockets = [client_sock, target_sock]
            running = True
            while running:
                readable, _, _ = select.select(sockets, [], [])
                for s in readable:
                    data = s.recv(4096)
                    if not data:
                        running = False
                        break
                    if s is client_sock:
                        target_sock.sendall(data)
                    else:
                        client_sock.sendall(data)

            client_sock.close()
            target_sock.close()
            print(f"[Proxy] Connection {addr} closed.")
    except KeyboardInterrupt:
        print("\n[Bridge] Proxy stopped.")
    finally:
        server.close()

def main():
    parser = argparse.ArgumentParser(description="Playdate Terminal Local TCP Bridge Helper")
    parser.add_argument("--mode", choices=["echo", "proxy"], default="echo", help="Bridge mode (echo or proxy)")
    parser.add_argument("--port", type=int, default=23, help="Local listening port (default: 23)")
    parser.add_argument("--target", type=str, default="telehack.com:23", help="Target host:port for proxy mode")
    args = parser.parse_args()

    if args.mode == "echo":
        run_echo_server(args.port)
    elif args.mode == "proxy":
        parts = args.target.split(":")
        thost = parts[0]
        tport = int(parts[1]) if len(parts) > 1 else 23
        run_proxy_server(args.port, thost, tport)

if __name__ == "__main__":
    main()
