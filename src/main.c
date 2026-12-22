// Glue between Lua and the C engine: one connection feeding one of two emulators.
#include "pd_api.h"
#include "net_socket.h"
#include "telnet.h"
#include "vt100.h"
#include "teletext.h"
#include "render.h"
#include <string.h>

#define MAX_BYTES_PER_FRAME 8192

static PlaydateAPI* pd;
static TelnetContext telnet;
static VT100Context vt;
static TeletextContext teletext;
static bool viewdata;

static void on_telnet_data(const char* data, size_t len, void* ud) {
    (void)ud;
    if (viewdata) teletext_write(&teletext, data, len);
    else vt100_write(&vt, data, len);
}

static void on_telnet_send(const char* data, size_t len, void* ud) {
    (void)ud;
    net_send(data, len);
}

static void on_vt_reply(const char* data, size_t len, void* ud) {
    (void)ud;
    telnet_send_user_text(&telnet, data, len);
}

// term_setView("80" | "50" | "viewdata")
static int l_set_view(lua_State* L) {
    (void)L;
    const char* view = pd->lua->getArgString(1);
    if (!view) return 0;
    viewdata = strcmp(view, "viewdata") == 0;
    if (viewdata) {
        telnet_set_size(&telnet, TELETEXT_COLS, TELETEXT_ROWS);
    } else {
        bool large = strcmp(view, "50") == 0;
        vt100_resize(&vt, large ? 50 : 80, large ? 18 : 24);
        telnet_set_size(&telnet, (uint16_t)vt.cols, (uint16_t)vt.rows);
    }
    return 0;
}

// term_connect(host, port)
static int l_connect(lua_State* L) {
    (void)L;
    const char* host = pd->lua->getArgString(1);
    int port = pd->lua->getArgInt(2);
    vt100_reset(&vt);
    teletext_init(&teletext);
    telnet_reset(&telnet);
    if (host) net_connect(host, port);
    return 0;
}

static int l_hang_up(lua_State* L) {
    (void)L;
    net_close();
    return 0;
}

// term_state() -> state name, error text
static int l_state(lua_State* L) {
    (void)L;
    static const char* names[] = { "idle", "asking", "connecting", "connected", "closed", "failed" };
    pd->lua->pushString(names[net_state()]);
    pd->lua->pushString(net_error());
    return 2;
}

static int l_poll(lua_State* L) {
    (void)L;
    char buf[1024];
    int total = 0, n;
    while (total < MAX_BYTES_PER_FRAME && (n = net_recv(buf, sizeof(buf))) > 0) {
        telnet_process_bytes(&telnet, (const uint8_t*)buf, (size_t)n);
        total += n;
    }
    net_update();
    return 0;
}

static int l_send(lua_State* L) {
    (void)L;
    const char* text = pd->lua->getArgString(1);
    if (!text) return 0;
    vt.scroll_offset = 0;
    if (viewdata) telnet_send_user_text(&telnet, text, strlen(text));
    else telnet_type(&telnet, text, strlen(text));
    return 0;
}

// term_sendArrow("A".."D"): up, down, right, left
static int l_send_arrow(lua_State* L) {
    (void)L;
    const char* dir = pd->lua->getArgString(1);
    if (!dir || !dir[0]) return 0;
    char seq[3] = { 0x1B, vt.app_cursor ? 'O' : '[', dir[0] };
    vt.scroll_offset = 0;
    telnet_type(&telnet, seq, sizeof(seq));
    return 0;
}

static int l_scroll(lua_State* L) {
    (void)L;
    if (!viewdata) vt100_scroll_view(&vt, pd->lua->getArgInt(1));
    return 0;
}

static int l_reveal(lua_State* L) {
    (void)L;
    teletext.reveal = !teletext.reveal;
    return 0;
}

static void mark_dirty(int first, int last) { pd->graphics->markUpdatedRows(first, last); }

// term_draw(height, width, blinkOn)
static int l_draw(lua_State* L) {
    (void)L;
    RenderOptions opt = { pd->lua->getArgInt(1), pd->lua->getArgInt(2), pd->lua->getArgBool(3) != 0 };
    if (opt.height < 0 || opt.height > SCREEN_H) opt.height = SCREEN_H;
    if (opt.width < 1 || opt.width > SCREEN_W) opt.width = SCREEN_W;
    uint8_t* frame = pd->graphics->getFrame();
    if (!frame) return 0;
    if (viewdata) render_teletext(&teletext, frame, opt, mark_dirty);
    else render_vt100(&vt, frame, opt, mark_dirty);
    return 0;
}

#ifdef _WINDLL
__declspec(dllexport)
#endif
int eventHandler(PlaydateAPI* api, PDSystemEvent event, uint32_t arg) {
    (void)arg;
    if (event == kEventInitLua) {
        static const struct { const char* name; lua_CFunction fn; } functions[] = {
            { "term_setView", l_set_view }, { "term_connect", l_connect },
            { "term_hangUp", l_hang_up },   { "term_state", l_state },
            { "term_poll", l_poll },        { "term_send", l_send },
            { "term_sendArrow", l_send_arrow }, { "term_scroll", l_scroll },
            { "term_reveal", l_reveal },    { "term_draw", l_draw },
        };
        pd = api;
        net_init(pd);
        vt100_init(&vt, 80, 24, on_vt_reply, NULL);
        teletext_init(&teletext);
        telnet_init(&telnet, 80, 24, on_telnet_data, on_telnet_send, NULL);
        for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); i++) {
            const char* err = NULL;
            if (!pd->lua->addFunction(functions[i].fn, functions[i].name, &err))
                pd->system->error("Could not register %s: %s", functions[i].name, err);
        }
    } else if (event == kEventTerminate && pd) {
        net_shutdown();
    }
    return 0;
}
