// Checks how calls succeed and fail, using a pretend Playdate network.
#include "net_socket.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static unsigned int now;
static WifiStatus wifi;
static TCPOpenCallback* open_cb;
static TCPConnectionCallback* closed_cb;
static int live, dummy, failures, checks;
static size_t waiting;

static void log_it(const char* f, ...) { (void)f; }
static unsigned int clock_ms(void) { return now; }
static WifiStatus status(void) { return wifi; }
static enum accessReply access_ok(const char* h, int p, bool s, const char* w, AccessRequestCallback* cb, void* u) {
    (void)h; (void)p; (void)s; (void)w; (void)cb; (void)u;
    return kAccessAllow;
}
static TCPConnection* new_conn(const char* h, int p, bool s) { (void)h; (void)p; (void)s; live++; return (TCPConnection*)&dummy; }
static void release(TCPConnection* c) { (void)c; live--; }
static void timeout(TCPConnection* c, int ms) { (void)c; (void)ms; }
static PDNetErr open_it(TCPConnection* c, TCPOpenCallback cb, void* u) { (void)c; (void)u; open_cb = cb; return NET_OK; }
static PDNetErr close_it(TCPConnection* c) { (void)c; return NET_OK; }
static void on_closed(TCPConnection* c, TCPConnectionCallback* cb) { (void)c; closed_cb = cb; }
static size_t available(TCPConnection* c) { (void)c; return waiting; }
static int read_it(TCPConnection* c, void* b, size_t n) { (void)c; memset(b, 'x', n); waiting -= n; return (int)n; }
static int write_it(TCPConnection* c, const void* b, size_t n) { (void)c; (void)b; return (int)n; }

static void check(const char* name, bool ok) {
    checks++;
    if (!ok) { failures++; printf("FAIL %s (state %d, \"%s\")\n", name, net_state(), net_error()); }
}
static void wait_ms(unsigned int ms) { for (unsigned int i = 0; i < ms; i += 50) { now += 50; net_update(); } }

int main(void) {
    static struct playdate_tcp tcp;
    static struct playdate_network network;
    static struct playdate_sys sys;
    static PlaydateAPI api;
    char buf[8];
    tcp.requestAccess = access_ok; tcp.newConnection = new_conn; tcp.release = release;
    tcp.setConnectTimeout = timeout; tcp.open = open_it; tcp.close = close_it;
    tcp.setConnectionClosedCallback = on_closed; tcp.getBytesAvailable = available;
    tcp.read = read_it; tcp.write = write_it;
    network.tcp = &tcp; network.getStatus = status;
    sys.logToConsole = log_it; sys.getCurrentTimeMilliseconds = clock_ms;
    api.network = &network; api.system = &sys;
    net_init(&api);

    wifi = kWifiNotConnected;
    net_connect("host", 23);
    wait_ms(14000);
    check("still trying while Wi-Fi may be joining", net_state() == NET_CONNECTING);
    wait_ms(1500);
    check("no Wi-Fi set up", net_state() == NET_FAILED && !strcmp(net_error(), "No Wi-Fi connection") && live == 0);

    wifi = kWifiNotAvailable;
    net_connect("host", 23);
    wait_ms(4000);
    check("old Wi-Fi status is not trusted at once", net_state() == NET_CONNECTING);
    wait_ms(1500);
    check("network out of range", net_state() == NET_FAILED && live == 0);

    wifi = kWifiConnected;
    net_connect("host", 23);
    wait_ms(29000);
    check("slow host gets time", net_state() == NET_CONNECTING);
    wait_ms(1500);
    check("host never answers", net_state() == NET_FAILED && !strcmp(net_error(), "No answer") && live == 0);

    net_connect("host", 23);
    open_cb((TCPConnection*)&dummy, NET_OK, NULL);
    wait_ms(60000);
    check("a good call stays up", net_state() == NET_CONNECTED);
    waiting = 5;
    closed_cb((TCPConnection*)&dummy, NET_CONNECTION_CLOSED);
    check("last data is read after hang-up", net_recv(buf, sizeof(buf)) == 5 && net_state() == NET_CONNECTED);
    net_recv(buf, sizeof(buf));
    check("then the call has ended", net_state() == NET_CLOSED);
    net_close();
    check("connections are released", live == 0);

    printf("%d network checks, %d failed\n", checks, failures);
    return failures != 0;
}
