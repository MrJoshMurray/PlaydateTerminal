#include "net_socket.h"
#include <string.h>

#define CONNECT_TIMEOUT_MS 15000

// Playdate doesn't always report a failed call (with no Wi-Fi set up it says
// nothing at all), so we keep our own time. Joining Wi-Fi can take over 10s.
#define WIFI_LIMIT_MS 15000
#define CALL_LIMIT_MS 30000
#define WIFI_SETTLE_MS 5000 // ignore a "no network" left over from an earlier call

static PlaydateAPI* pd;
static const struct playdate_tcp* tcp;

static TCPConnection* conn;
static NetState state = NET_IDLE;
static char error_text[64];
static char want_host[128];
static int want_port;
static int request_id;     // tells stale permission replies from the current one
static unsigned int call_started;
static bool remote_closed; // hung up, but there may still be data to read

// Old connections on their way out. On the device closing may carry on in the
// background, so they are closed from the main loop (never from a menu or a
// callback) and their memory is kept for a while afterwards.
#define MAX_OLD 8
#define RELEASE_DELAY_MS 10000
static struct { TCPConnection* conn; bool closed; unsigned int closed_at; } old[MAX_OLD];

static char tx[1024];      // bytes the network stack couldn't take yet
static size_t tx_len;

static const char* describe(PDNetErr err) {
    switch (err) {
        case NET_NO_DEVICE: return "No Wi-Fi hardware";
        case NET_NOT_CONNECTED_TO_AP: return "No Wi-Fi connection";
        case NET_CONNECTION_CLOSED: return "Connection refused";
        case NET_BUSY: return "Network busy";
        case NET_READ_TIMEOUT: case NET_WRITE_TIMEOUT: return "No answer";
        default: return "Could not connect";
    }
}

static void fail(const char* why) {
    state = NET_FAILED;
    pd->system->logToConsole("Connection failed: %s", why);
    strncpy(error_text, why, sizeof(error_text) - 1);
}

void net_init(PlaydateAPI* api) {
    pd = api;
    tcp = pd->network->tcp;
}

static void on_closed(TCPConnection* c, PDNetErr err) {
    if (c != conn) return;
    if (state == NET_CONNECTED) remote_closed = true;
    else if (state == NET_CONNECTING) fail(describe(err));
}

static void on_open(TCPConnection* c, PDNetErr err, void* ud) {
    (void)ud;
    if (c != conn || state != NET_CONNECTING) return;
    if (err == NET_OK) state = NET_CONNECTED;
    else fail(describe(err));
}

static void open_connection(void) {
    conn = tcp->newConnection(want_host, want_port, false);
    if (!conn) {
        fail("Could not connect");
        return;
    }
    state = NET_CONNECTING;
    call_started = pd->system->getCurrentTimeMilliseconds();
    tcp->setConnectTimeout(conn, CONNECT_TIMEOUT_MS);
    tcp->setConnectionClosedCallback(conn, on_closed);
    PDNetErr err = tcp->open(conn, on_open, NULL);
    if (err != NET_OK && state == NET_CONNECTING) fail(describe(err));
}

static void on_access(bool allowed, void* ud) {
    if ((int)(intptr_t)ud != request_id || state != NET_ASKING) return;
    if (allowed) open_connection();
    else fail("Network access not allowed");
}

void net_connect(const char* host, int port) {
    net_close();
    strncpy(want_host, host, sizeof(want_host) - 1);
    want_port = port;
    state = NET_ASKING;
    request_id++;
    enum accessReply r = tcp->requestAccess(want_host, port, false, "To call this service.",
                                            on_access, (void*)(intptr_t)request_id);
    if (state != NET_ASKING) return; // already answered through the callback
    if (r == kAccessAllow) open_connection();
    else if (r == kAccessDeny) fail("Network access not allowed");
}

static void drop_connection(void) {
    TCPConnection* c = conn;
    conn = NULL; // callbacks from it are ignored from here on
    if (!c) return;
    for (int i = 0; i < MAX_OLD; i++) {
        if (old[i].conn) continue;
        old[i].conn = c;
        old[i].closed = false;
        return;
    }
    tcp->close(c); // no room to remember it: losing a little memory is safer
}

static void clear_old(void) {
    unsigned int now = pd->system->getCurrentTimeMilliseconds();
    for (int i = 0; i < MAX_OLD; i++) {
        if (!old[i].conn) continue;
        if (!old[i].closed) {
            old[i].closed = true;
            old[i].closed_at = now;
            tcp->close(old[i].conn);
        } else if (now - old[i].closed_at > RELEASE_DELAY_MS) {
            TCPConnection* c = old[i].conn;
            old[i].conn = NULL;
            tcp->release(c);
        }
    }
}

// The app is quitting: close everything, and leave the memory to the system.
void net_shutdown(void) {
    net_close();
    for (int i = 0; i < MAX_OLD; i++) {
        if (old[i].conn && !old[i].closed) tcp->close(old[i].conn);
        old[i].conn = NULL;
    }
}

void net_close(void) {
    state = NET_IDLE;
    request_id++;
    remote_closed = false;
    tx_len = 0;
    memset(error_text, 0, sizeof(error_text));
    memset(want_host, 0, sizeof(want_host));
    drop_connection();
}

NetState net_state(void) { return state; }
const char* net_error(void) { return error_text; }

int net_recv(char* buffer, size_t max) {
    if (!conn || state != NET_CONNECTED) return 0;
    // read() waits for the full amount, so only ask for what is already here.
    size_t avail = tcp->getBytesAvailable(conn);
    if (avail == 0) {
        if (remote_closed) state = NET_CLOSED;
        return 0;
    }
    int n = tcp->read(conn, buffer, avail < max ? avail : max);
    if (n < 0) {
        state = NET_CLOSED;
        return 0;
    }
    return n;
}

static void flush_tx(void) {
    if (!conn || state != NET_CONNECTED || tx_len == 0) return;
    int n = tcp->write(conn, tx, tx_len);
    if (n == NET_WRITE_BUSY || n == NET_BUSY) return;
    if (n < 0) {
        remote_closed = true;
        tx_len = 0;
        return;
    }
    if ((size_t)n > tx_len) n = (int)tx_len;
    tx_len -= (size_t)n;
    memmove(tx, tx + n, tx_len);
}

void net_send(const char* data, size_t len) {
    if (state != NET_CONNECTED) return;
    if (len > sizeof(tx) - tx_len) flush_tx();
    if (len > sizeof(tx) - tx_len) return; // hopelessly backed up
    memcpy(tx + tx_len, data, len);
    tx_len += len;
}

static void check_time(void) {
    if (state != NET_CONNECTING) return;
    unsigned int elapsed = pd->system->getCurrentTimeMilliseconds() - call_started;
    WifiStatus wifi = pd->network->getStatus();
    const char* why = NULL;
    if (wifi == kWifiNotAvailable && elapsed > WIFI_SETTLE_MS) why = "No Wi-Fi network found";
    else if (wifi != kWifiConnected && elapsed > WIFI_LIMIT_MS) why = "No Wi-Fi connection";
    else if (elapsed > CALL_LIMIT_MS) why = "No answer";
    if (why) {
        fail(why);
        drop_connection();
    }
}

void net_update(void) {
    check_time();
    flush_tx();
    clear_old();
}
