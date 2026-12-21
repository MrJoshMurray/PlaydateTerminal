# Playdate Terminal Client

A standalone ANSI/VT100 and Teletext (Mode 7) terminal client for the Playdate handheld, built as a C + Lua hybrid using the Playdate SDK.

This project is designed to behave like a small, portable terminal emulator: it connects over Telnet, renders ANSI escape sequences, supports Teletext pages, and offers a Playdate-friendly on-screen keyboard and dialler.

## Features

- ANSI/VT100 emulation
  - Grid-based terminal buffer with a 50 x 20 standard view on the Playdate screen.
  - Character styling for normal, bold, inverse and underline text.
  - Support for common ANSI escape sequences, including cursor movement, clears, erases and SGR styling.

- Teletext (Mode 7 / Ceefax) emulation
  - 40 x 25 Teletext grid decoding.
  - Support for serial attribute control codes.
  - Mosaic graphics rendering for teletext-style layouts.
  - Quick switching between VT100 and Teletext modes from the system menu.

- Telnet protocol handling
  - RFC 854-style state machine with IAC parsing.
  - Negotiation of NAWS, WILL/WONT/DO/DONT options and terminal type negotiation.
  - Handles user text transmission and incoming terminal data cleanly.

- Directory and dial menu
  - Loads a configurable host list from JSON or plain text.
  - Supports direct dialling from the Playdate system menu or the in-app directory overlay.

- Input and usability
  - On-screen virtual keyboard with QWERTY and symbol layouts.
  - D-pad navigation and A/B button actions.
  - Crank-assisted character selection and scrolling.

- Local testing helpers
  - Python bridge utility for simulator and local Telnet testing.
  - Separate VT100 and Teletext test servers for development and debug work.

---

## Repository layout

```text
~/PlaydateTerminal/
├── CMakeLists.txt                 # Playdate CMake build script
├── README.md                      # Project overview and build instructions
├── Source/                        # Lua game code and Playdate assets
│   ├── main.lua                   # App bootstrap, networking and frame loop
│   ├── directory.lua              # Directory listing and dialler UI
│   ├── directory.json             # Example JSON dial list
│   ├── hosts.txt                  # Example plain-text dial list
│   ├── keyboard.lua               # Virtual keyboard logic
│   ├── modem_anim.lua             # Dialling animation and modem mascot
│   ├── pdxinfo                    # Playdate metadata
│   ├── statusbar.lua              # Top status bar and connection state
│   ├── terminal_ui.lua            # VT100/Teletext rendering logic
│   └── ...
├── src/                           # Native C code
│   ├── main.c                     # Lua binding layer and event handler
│   ├── net_socket.c/.h           # Cross-platform TCP socket helpers
│   ├── telnet.c/.h               # Telnet parser and negotiation logic
│   ├── vt100.c/.h                # VT100 emulation state machine
│   ├── teletext.c/.h             # Teletext decoder and rendering
│   └── ...
├── tools/                         # Local test utilities
│   ├── bridge.py                 # Local TCP bridge / proxy tool
│   ├── test_telnet_server.py     # VT100 test server
│   ├── test_teletext_server.py   # Teletext test server
│   └── ...
├── .gitignore
└── build/                        # Generated CMake build directory
```

---

## Directory setup

You can place your host list in the `Source` directory before packaging, or keep it in your Playdate data folder. The project supports two formats.

### 1. JSON format
Use `Source/directory.json` or `Source/hosts.json`.

```json
[
  { "name": "Telehack BBS", "host": "telehack.com", "port": 23 },
  { "name": "Local Echo Server", "host": "127.0.0.1", "port": 23 },
  { "name": "Local VT100 Test Server", "host": "127.0.0.1", "port": 2323 },
  { "name": "Local Teletext Server", "host": "127.0.0.1", "port": 2324 }
]
```

### 2. Plain text format
Use `Source/hosts.txt` or `Source/directory.txt`.

```text
# Playdate Terminal Directory
# Format: Friendly Name, Host/IP, Port
Telehack BBS, telehack.com, 23
Local Echo Server, 127.0.0.1, 23
Local VT100 Test Server, 127.0.0.1, 2323
Local Teletext Server, 127.0.0.1, 2324
```

To dial a host, open the system menu, choose **Directory**, move with the D-pad or crank, and press **A**.

---

## Building and running

### Requirements

- Playdate SDK installed and `PLAYDATE_SDK_PATH` exported.
- CMake 3.14 or newer.
- A working C toolchain (Clang or GCC).
- Python 3 for the test helper scripts.

### Build steps

From the project root:

```bash
export PATH="/opt/homebrew/bin:$PATH"
export PLAYDATE_SDK_PATH="$HOME/Developer/PlaydateSDK"
cmake -S . -B build
cmake --build build
```

This produces the packaged Playdate game bundle in the project root.

### Running locally

Open the generated `.pdx` package in the Playdate Simulator or deploy it to a device.

---

## Local test servers

The simulator and device can connect to local Python test services for development.

### 1. Echo / BBS-style server

```bash
python3 tools/bridge.py --mode echo --port 23
```

### 2. VT100 feature test server

```bash
python3 tools/test_telnet_server.py
```

### 3. Proxy to a remote host

```bash
python3 tools/bridge.py --mode proxy --port 2323 --target telehack.com:23
```

---

## Controls

| Action | Control |
|---|---|
| Move virtual keyboard highlight | D-pad up/down/left/right |
| Select key | A button |
| Backspace / dismiss | B button |
| Crank input | Crank rotation |
| Open system menu | System menu button |
| Toggle keyboard | System menu → Keyboard |
| Connect to host | System menu → Connect |
| Disconnect | System menu → Disconnect |

---

## Licence

MIT Licence.
