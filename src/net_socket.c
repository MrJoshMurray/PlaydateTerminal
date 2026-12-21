#include "net_socket.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if TARGET_PLAYDATE
// --- Device implementation: uses the official playdate->network->tcp API,
// since real hardware has no POSIX socket layer. This is callback-driven
// (access request -> open -> read/write) rather than blocking/nonblocking
// POSIX calls, but exposes the same net_socket_* interface as the simulator
// build so telnet.c/vt100.c/main.c don't need to know which one is in use.

static const struct playdate_tcp* g_tcp = NULL;

void net_socket_init(PlaydateAPI* pd) {
    if (pd) {
        g_tcp = pd->network->tcp;
    }
}

NetSocket* net_socket_create(void) {
    NetSocket* sock = (NetSocket*)malloc(sizeof(NetSocket));
    if (!sock) return NULL;
    memset(sock, 0, sizeof(NetSocket));
    return sock;
}

static void on_tcp_access(bool allowed, void* userdata) {
    NetSocket* sock = (NetSocket*)userdata;
    if (!sock) return;

    if (!allowed) {
        sock->access_denied = true;
        sock->connecting = false;
        snprintf(sock->last_error, sizeof(sock->last_error), "Network access denied");
        return;
    }

    sock->access_granted = true;
    if (!g_tcp) return;

    sock->conn = g_tcp->newConnection(sock->pending_host, sock->pending_port, false);
    if (!sock->conn) {
        sock->connecting = false;
        snprintf(sock->last_error, sizeof(sock->last_error), "Failed to create TCP connection");
        return;
    }
    g_tcp->setConnectionClosedCallback(sock->conn, NULL);
    PDNetErr err = g_tcp->open(sock->conn, NULL, NULL);
    if (err != NET_OK) {
        sock->connecting = false;
        snprintf(sock->last_error, sizeof(sock->last_error), "TCP open failed (%d)", (int)err);
    }
}

bool net_socket_connect(NetSocket* sock, const char* host, int port) {
    if (!sock || !g_tcp) return false;
    net_socket_close(sock);

    snprintf(sock->pending_host, sizeof(sock->pending_host), "%s", host);
    sock->pending_port = port;
    sock->connecting = true;
    sock->access_granted = false;
    sock->access_denied = false;

    enum accessReply access = g_tcp->requestAccess(host, port, false, "Telnet connection", on_tcp_access, sock);
    if (access == kAccessDeny) {
        sock->access_denied = true;
        sock->connecting = false;
        snprintf(sock->last_error, sizeof(sock->last_error), "Network access denied");
        return false;
    } else if (access == kAccessAllow) {
        on_tcp_access(true, sock);
    }
    // kAccessAsk: wait for the on_tcp_access callback once the user responds.

    return !sock->access_denied;
}

int net_socket_send(NetSocket* sock, const char* buffer, size_t length) {
    if (!sock || !g_tcp || !sock->conn || !sock->connected) return -1;
    return g_tcp->write(sock->conn, buffer, length);
}

int net_socket_recv(NetSocket* sock, char* buffer, size_t max_length) {
    if (!sock || !g_tcp || !sock->conn) return sock && sock->connecting ? 0 : -1;

    if (!sock->connected) {
        // Still waiting on access/open; nothing to read yet.
        if (sock->access_denied) return -1;
        return 0;
    }

    size_t avail = g_tcp->getBytesAvailable(sock->conn);
    if (avail == 0) return 0;

    int n = g_tcp->read(sock->conn, buffer, (unsigned int)max_length);
    if (n < 0) {
        sock->connected = false;
        return -1;
    }
    return n;
}

void net_socket_close(NetSocket* sock) {
    if (!sock) return;
    if (sock->conn && g_tcp) {
        g_tcp->close(sock->conn);
        g_tcp->release(sock->conn);
    }
    sock->conn = NULL;
    sock->connected = false;
    sock->connecting = false;
}

void net_socket_free(NetSocket* sock) {
    if (!sock) return;
    net_socket_close(sock);
    free(sock);
}

bool net_socket_is_connected(NetSocket* sock) {
    if (!sock) return false;
    // The open callback isn't wired (kept NULL above so this stays simple),
    // so treat "connecting with no error and access granted" as connected
    // once the connection object exists and hasn't reported a close/error.
    if (sock->conn && sock->connecting && sock->access_granted && g_tcp) {
        if (g_tcp->getError(sock->conn) == NET_OK) {
            sock->connected = true;
            sock->connecting = false;
        }
    }
    return sock->connected;
}

#else
// --- Simulator implementation: plain BSD sockets, since the simulator runs
// as a regular process on the host OS with full POSIX networking.
#include <errno.h>

void net_socket_init(PlaydateAPI* pd) {
    (void)pd; // Not needed; the simulator uses BSD sockets directly.
}

#ifdef _WIN32
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#endif

#ifdef _WIN32
static bool winsock_initialized = false;
#endif

static void init_winsock(void) {
#ifdef _WIN32
    if (!winsock_initialized) {
        WSADATA wsaData;
        WSAStartup(MAKEWORD(2, 2), &wsaData);
        winsock_initialized = true;
    }
#endif
}

NetSocket* net_socket_create(void) {
    init_winsock();
    NetSocket* sock = (NetSocket*)malloc(sizeof(NetSocket));
    if (!sock) return NULL;
    sock->fd = INVALID_SOCKET_VAL;
    sock->connected = false;
    sock->connecting = false;
    sock->last_error[0] = '\0';
    return sock;
}

static void set_nonblocking(socket_t fd) {
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags != -1) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
#endif
}

bool net_socket_connect(NetSocket* sock, const char* host, int port) {
    if (!sock) return false;
    net_socket_close(sock);

    struct addrinfo hints, *res = NULL, *p = NULL;
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET; // IPv4
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        snprintf(sock->last_error, sizeof(sock->last_error), "Failed to resolve host %s", host);
        return false;
    }

    for (p = res; p != NULL; p = p->ai_next) {
        sock->fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock->fd == INVALID_SOCKET_VAL) continue;

        set_nonblocking(sock->fd);

        int ret = connect(sock->fd, p->ai_addr, (socklen_t)p->ai_addrlen);
        if (ret == 0) {
            sock->connected = true;
            sock->connecting = false;
            break;
        } else {
#ifdef _WIN32
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK) {
                sock->connecting = true;
                break;
            }
#else
            if (errno == EINPROGRESS) {
                sock->connecting = true;
                break;
            }
#endif
        }
        net_socket_close(sock);
    }

    freeaddrinfo(res);

    if (sock->fd == INVALID_SOCKET_VAL) {
        snprintf(sock->last_error, sizeof(sock->last_error), "Connection failed");
        return false;
    }

    return true;
}

int net_socket_send(NetSocket* sock, const char* buffer, size_t length) {
    if (!sock || sock->fd == INVALID_SOCKET_VAL || !sock->connected) return -1;
#ifdef _WIN32
    int sent = send(sock->fd, buffer, (int)length, 0);
#else
    ssize_t sent = send(sock->fd, buffer, length, 0);
#endif
    return (int)sent;
}

int net_socket_recv(NetSocket* sock, char* buffer, size_t max_length) {
    if (!sock || sock->fd == INVALID_SOCKET_VAL) return -1;

    if (sock->connecting) {
        // Check if connection completed
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET(sock->fd, &wset);
        struct timeval tv = {0, 0};
        int sel = select((int)sock->fd + 1, NULL, &wset, NULL, &tv);
        if (sel > 0 && FD_ISSET(sock->fd, &wset)) {
            int err = 0;
            socklen_t len = sizeof(err);
            getsockopt(sock->fd, SOL_SOCKET, SO_ERROR, (char*)&err, &len);
            if (err == 0) {
                sock->connected = true;
                sock->connecting = false;
            } else {
                sock->connecting = false;
                net_socket_close(sock);
                return -1;
            }
        } else {
            return 0;
        }
    }

    if (!sock->connected) return -1;

#ifdef _WIN32
    int n = recv(sock->fd, buffer, (int)max_length, 0);
    if (n < 0) {
        int err = WSAGetLastError();
        if (err == WSAEWOULDBLOCK) return 0;
        sock->connected = false;
        return -1;
    }
#else
    ssize_t n = recv(sock->fd, buffer, max_length, 0);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
        sock->connected = false;
        return -1;
    }
#endif
    if (n == 0) {
        sock->connected = false; // Server closed connection
    }
    return (int)n;
}

void net_socket_close(NetSocket* sock) {
    if (!sock) return;
    if (sock->fd != INVALID_SOCKET_VAL) {
#ifdef _WIN32
        closesocket(sock->fd);
#else
        close(sock->fd);
#endif
        sock->fd = INVALID_SOCKET_VAL;
    }
    sock->connected = false;
    sock->connecting = false;
}

void net_socket_free(NetSocket* sock) {
    if (!sock) return;
    net_socket_close(sock);
    free(sock);
}

bool net_socket_is_connected(NetSocket* sock) {
    return sock && sock->connected;
}

#endif // TARGET_PLAYDATE

