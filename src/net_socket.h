#ifndef NET_SOCKET_H
#define NET_SOCKET_H

#include <stddef.h>
#include <stdbool.h>
#include "pd_api.h"

// Must be called once at startup (from eventHandler) so the device build can
// reach playdate->network->tcp. No-op on the simulator, which still uses
// plain BSD sockets.
void net_socket_init(PlaydateAPI* pd);

#if TARGET_PLAYDATE
// Real hardware has no POSIX socket layer; networking goes through the
// official playdate->network->tcp API instead (see pd_api_network.h).
typedef struct {
    TCPConnection* conn;
    bool connected;
    bool connecting;      // requesting access and/or opening the connection
    bool access_granted;
    bool access_denied;
    char pending_host[128];
    int pending_port;
    char last_error[128];
} NetSocket;

#else
#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET socket_t;
#define INVALID_SOCKET_VAL INVALID_SOCKET
#else
typedef int socket_t;
#define INVALID_SOCKET_VAL (-1)
#endif

typedef struct {
    socket_t fd;
    bool connected;
    bool connecting;
    char last_error[128];
} NetSocket;

#endif

NetSocket* net_socket_create(void);
bool net_socket_connect(NetSocket* sock, const char* host, int port);
int net_socket_send(NetSocket* sock, const char* buffer, size_t length);
int net_socket_recv(NetSocket* sock, char* buffer, size_t max_length);
void net_socket_close(NetSocket* sock);
void net_socket_free(NetSocket* sock);
bool net_socket_is_connected(NetSocket* sock);

#endif // NET_SOCKET_H


