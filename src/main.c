#include "pd_api.h"
#include "net_socket.h"
#include "telnet.h"
#include "vt100.h"
#include "teletext.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static PlaydateAPI* pd_api = NULL;
static NetSocket* g_socket = NULL;
static TelnetContext g_telnet;
static VT100Context g_vt100;
static TeletextContext g_teletext;

// Emulation mode: 0 = VT100, 1 = Teletext
static int g_emulation_mode = 0;

static void on_telnet_data(const char* data, size_t len, void* user_data) {
    (void)user_data;
    if (g_emulation_mode == 1) {
        teletext_write(&g_teletext, data, len);
    } else {
        vt100_write(&g_vt100, data, len);
    }
}

static void on_telnet_send(const char* data, size_t len, void* user_data) {
    (void)user_data;
    if (g_socket && net_socket_is_connected(g_socket)) {
        net_socket_send(g_socket, data, len);
    }
}

static int lua_connect(lua_State* L) {
    const char* host = pd_api->lua->getArgString(1);
    int port = pd_api->lua->getArgInt(2);
    if (!host || port <= 0) {
        pd_api->lua->pushBool(0);
        return 1;
    }

    if (!g_socket) {
        g_socket = net_socket_create();
    }

    vt100_clear(&g_vt100);
    bool ok = net_socket_connect(g_socket, host, port);
    pd_api->lua->pushBool(ok ? 1 : 0);
    return 1;
}

static int lua_disconnect(lua_State* L) {
    (void)L;
    if (g_socket) {
        net_socket_close(g_socket);
    }
    pd_api->lua->pushBool(1);
    return 1;
}

static int lua_send(lua_State* L) {
    const char* text = pd_api->lua->getArgString(1);
    if (text) {
        size_t len = strlen(text);
        telnet_send_user_text(&g_telnet, text, len);
    }
    return 0;
}

static int lua_poll(lua_State* L) {
    (void)L;
    if (g_socket && (net_socket_is_connected(g_socket) || g_socket->connecting)) {
        char buf[512];
        int n = net_socket_recv(g_socket, buf, sizeof(buf));
        if (n > 0) {
            telnet_process_bytes(&g_telnet, (const uint8_t*)buf, (size_t)n);
        }
    }
    return 0;
}

static int lua_is_connected(lua_State* L) {
    (void)L;
    bool conn = g_socket ? net_socket_is_connected(g_socket) : false;
    pd_api->lua->pushBool(conn ? 1 : 0);
    return 1;
}

static int lua_get_cursor(lua_State* L) {
    (void)L;
    pd_api->lua->pushInt(g_vt100.cursor_x + 1); // 1-based index for Lua
    pd_api->lua->pushInt(g_vt100.cursor_y + 1);
    pd_api->lua->pushBool(g_vt100.cursor_visible ? 1 : 0);
    return 3;
}

static int lua_set_dimensions(lua_State* L) {
    int cols = pd_api->lua->getArgInt(1);
    int rows = pd_api->lua->getArgInt(2);
    if (cols > 0 && rows > 0) {
        vt100_resize(&g_vt100, cols, rows);
        telnet_send_naws(&g_telnet, cols, rows);
    }
    return 0;
}

static int lua_get_cell(lua_State* L) {
    int row = pd_api->lua->getArgInt(1) - 1; // Convert to 0-based
    int col = pd_api->lua->getArgInt(2) - 1;

    const VTCell* cell = vt100_get_cell(&g_vt100, row, col);
    if (!cell) {
        pd_api->lua->pushNil();
        return 1;
    }

    char str_buf[2] = { cell->ch, '\0' };
    pd_api->lua->pushString(str_buf);
    pd_api->lua->pushBool(cell->bold);
    pd_api->lua->pushBool(cell->inverse);
    pd_api->lua->pushBool(cell->underline);
    return 4;
}

static int lua_set_scroll_offset(lua_State* L) {
    int offset = pd_api->lua->getArgInt(1);
    if (offset < 0) offset = 0;
    vt100_set_scroll_offset(&g_vt100, (uint16_t)offset);
    return 0;
}

static int lua_get_history_count(lua_State* L) {
    (void)L;
    pd_api->lua->pushInt(vt100_get_history_count(&g_vt100));
    return 1;
}


static int lua_get_dimensions(lua_State* L) {
    (void)L;
    pd_api->lua->pushInt(g_vt100.cols);
    pd_api->lua->pushInt(g_vt100.rows);
    return 2;
}

static int lua_set_mode(lua_State* L) {
    const char* mode = pd_api->lua->getArgString(1);
    if (mode && strcmp(mode, "teletext") == 0) {
        g_emulation_mode = 1;
        vt100_resize(&g_vt100, TELETEXT_COLS, TELETEXT_ROWS);
        telnet_send_naws(&g_telnet, TELETEXT_COLS, TELETEXT_ROWS);
    } else {
        g_emulation_mode = 0;
        vt100_resize(&g_vt100, 50, 20);
        telnet_send_naws(&g_telnet, 50, 20);
    }
    return 0;
}

static int lua_get_mode(lua_State* L) {
    (void)L;
    if (g_emulation_mode == 1) {
        pd_api->lua->pushString("teletext");
    } else {
        pd_api->lua->pushString("vt100");
    }
    return 1;
}

static int lua_teletext_get_cell(lua_State* L) {
    int row = pd_api->lua->getArgInt(1) - 1;
    int col = pd_api->lua->getArgInt(2) - 1;

    const TeletextCell* cell = teletext_get_cell(&g_teletext, row, col);
    if (!cell) {
        pd_api->lua->pushNil();
        return 1;
    }

    char str_buf[2] = { cell->ch, '\0' };
    pd_api->lua->pushString(str_buf);
    pd_api->lua->pushBool(cell->is_mosaic);
    pd_api->lua->pushInt(cell->mosaic_mask);
    pd_api->lua->pushInt(cell->fg_color);
    pd_api->lua->pushInt(cell->bg_color);
    pd_api->lua->pushBool(cell->separated);
    pd_api->lua->pushBool(cell->flash);
    pd_api->lua->pushBool(cell->double_height);
    return 8;
}

#ifdef _WINDLL
__declspec(dllexport)
#endif
int eventHandler(PlaydateAPI* pd, PDSystemEvent event, uint32_t arg) {
    (void)arg;
    if (event == kEventInit || event == kEventInitLua) {
        pd_api = pd;
        net_socket_init(pd);

        vt100_init(&g_vt100, 50, 20); // Default 50 cols x 20 rows
        teletext_init(&g_teletext);
        telnet_init(&g_telnet, 50, 20, on_telnet_data, on_telnet_send, NULL);

        const char* err = NULL;
        pd->lua->addFunction(lua_connect, "telnet_connect", &err);
        pd->lua->addFunction(lua_disconnect, "telnet_disconnect", &err);
        pd->lua->addFunction(lua_send, "telnet_send", &err);
        pd->lua->addFunction(lua_poll, "telnet_poll", &err);
        pd->lua->addFunction(lua_is_connected, "telnet_isConnected", &err);
        pd->lua->addFunction(lua_get_cursor, "telnet_getCursor", &err);
        pd->lua->addFunction(lua_set_dimensions, "telnet_setDimensions", &err);
        pd->lua->addFunction(lua_get_cell, "telnet_getCell", &err);
        pd->lua->addFunction(lua_set_scroll_offset, "telnet_setScrollOffset", &err);
        pd->lua->addFunction(lua_get_history_count, "telnet_getHistoryCount", &err);
        pd->lua->addFunction(lua_get_dimensions, "telnet_getDimensions", &err);
        pd->lua->addFunction(lua_set_mode, "telnet_setMode", &err);
        pd->lua->addFunction(lua_get_mode, "telnet_getMode", &err);
        pd->lua->addFunction(lua_teletext_get_cell, "teletext_getCell", &err);
    }
    return 0;
}
