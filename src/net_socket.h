#ifndef NET_SOCKET_H
#define NET_SOCKET_H

#include "pd_api.h"
#include <stdbool.h>
#include <stddef.h>

// One outgoing TCP connection, using Playdate's own network API on both the
// device and the Simulator so that they behave the same way.

typedef enum {
    NET_IDLE,
    NET_ASKING,     // waiting for the user to allow network access
    NET_CONNECTING,
    NET_CONNECTED,
    NET_CLOSED,     // was connected, and the far end hung up
    NET_FAILED
} NetState;

void net_init(PlaydateAPI* pd);
void net_connect(const char* host, int port);
void net_close(void);
void net_shutdown(void);
NetState net_state(void);
const char* net_error(void);
int net_recv(char* buffer, size_t max); // never blocks; 0 if nothing is waiting
void net_send(const char* data, size_t len);
void net_update(void);                  // call once per frame

#endif
