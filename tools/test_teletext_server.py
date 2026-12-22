#!/usr/bin/env python3
"""
Interactive Teletext / Mode 7 Test Server for Playdate Terminal Client
Sends Teletext / Ceefax style pages with mosaic block graphics and control codes.
"""

import socket
import time

def build_teletext_sample_page():
    # 40 columns x 24 rows
    # Teletext control codes:
    # 0x01..0x07: Alpha Colors (Red, Green, Yellow, Blue, Magenta, Cyan, White)
    # 0x11..0x17: Mosaic Colors
    # 0x1D: New Background
    # 0x1C: Black Background

    lines = []

    # Row 0: Header banner
    # 0x13 = Mosaic Yellow, 0x1D = New Background, mosaic block graphics header
    hdr_mosaics = chr(0x13) + chr(0x1D) + " " + chr(0x23) * 36 + chr(0x1C)
    lines.append(hdr_mosaics)

    # Row 1: Title
    lines.append(chr(0x03) + " CEEFAX 100 " + chr(0x07) + "Playdate Teletext" + chr(0x06) + " 12 Sep")

    # Row 2: Divider
    lines.append(chr(0x16) + chr(0x1D) + " " + chr(0x2A) * 36 + chr(0x1C))

    # Row 3: Blank
    lines.append("")

    # Row 4: News headlines
    lines.append(chr(0x02) + "NEWS HEADLINES")

    # Row 5-7: Mosaic graphic logo box
    # Using 2x3 block graphics characters (0x20..0x3F / 0x60..0x7F)
    lines.append(chr(0x11) + " " + chr(0x2F) * 10 + chr(0x07) + " 101 Playdate Console News")
    lines.append(chr(0x12) + " " + chr(0x35) * 10 + chr(0x07) + " 102 Local TCP Telnet Bridge")
    lines.append(chr(0x13) + " " + chr(0x2F) * 10 + chr(0x07) + " 103 VT100 & Teletext Engine")

    lines.append("")
    lines.append(chr(0x06) + "WEATHER FORECAST")
    lines.append(chr(0x17) + " " + chr(0x2A) * 5 + chr(0x03) + " Sunny on 1-bit screen! 22C")

    lines.append("")
    lines.append(chr(0x05) + "SYSTEM STATUS")
    lines.append(" Mode: Teletext (Viewdata 40x24)")
    lines.append(" Display: 400x240 Monochrome Grid")

    lines.append("")
    lines.append(chr(0x14) + chr(0x1D) + " " + chr(0x23) * 36 + chr(0x1C))
    lines.append(chr(0x01) + "Press '1'-'4' for pages, 'q' to quit.")

    # Viewdata sends attributes as ESC plus a letter, not as bare control codes.
    def encode(line):
        text = "".join("\x1b" + chr(ord(c) + 0x40) if ord(c) < 0x20 else c for c in line)
        return text if len(line) == 40 else text + "\r\n" # full rows wrap by themselves

    return "".join(encode(line) for line in lines) + "> \x11"

def main():
    port = 2324
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('0.0.0.0', port))
    server.listen(1)
    print(f"[Teletext Test] Server listening on port {port}...")

    try:
        while True:
            client, addr = server.accept()
            print(f"[Teletext Test] Connected to {addr}")

            # Send FormFeed to clear screen
            client.sendall(b"\x0C")
            page = build_teletext_sample_page()
            client.sendall(page.encode('latin1'))

            while True:
                data = client.recv(1024)
                if not data:
                    break
                text = data.decode('latin1', errors='replace')
                if 'q' in text:
                    client.sendall(b"\r\nDisconnecting...\r\n")
                    break
                elif '1' in text or '2' in text or '3' in text:
                    client.sendall(b"\x0C") # FormFeed
                    client.sendall(page.encode('latin1'))
                else:
                    client.sendall(text.encode('latin1'))

            client.close()
            print(f"[Teletext Test] Disconnected {addr}")

    except KeyboardInterrupt:
        print("\n[Teletext Test] Server stopped.")
    finally:
        server.close()

if __name__ == "__main__":
    main()
