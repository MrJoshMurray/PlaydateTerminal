#ifndef VT100_H
#define VT100_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define VT100_MAX_COLS 80
#define VT100_MAX_ROWS 24
#define VT100_HISTORY_ROWS 200
#define VT100_MAX_PARAMS 16

enum {
    VT_ATTR_BOLD = 1,
    VT_ATTR_UNDERLINE = 2,
    VT_ATTR_INVERSE = 4,
    VT_ATTR_CONCEAL = 8
};

typedef struct {
    uint8_t ch;     // CP437 code
    uint8_t attr;   // VT_ATTR_*
    uint8_t fg : 4; // ANSI colour 0-15
    uint8_t bg : 4;
} VTCell;

typedef enum {
    VT_STATE_TEXT,
    VT_STATE_ESC,
    VT_STATE_CHARSET,    // ESC ( and friends: one more byte follows
    VT_STATE_CSI,
    VT_STATE_STRING,     // OSC/DCS/APC/PM: skipped up to BEL or ST
    VT_STATE_STRING_ESC
} VTParserState;

typedef struct {
    int x, y;
    VTCell pen;
    bool graphics[2];
    int shift;
} VTSaved;

typedef void (*VTReplyCallback)(const char* data, size_t len, void* user_data);

typedef struct {
    int cols, rows;
    VTCell cells[VT100_MAX_ROWS][VT100_MAX_COLS];
    VTCell alt_store[VT100_MAX_ROWS][VT100_MAX_COLS]; // main screen while the alternate is shown
    bool alt_active;

    // Lines pushed off the top, as a ring buffer.
    VTCell history[VT100_HISTORY_ROWS][VT100_MAX_COLS];
    int history_head, history_count, scroll_offset;

    int cursor_x, cursor_y;
    bool wrap_pending; // last column filled; wrap when the next character arrives
    bool cursor_visible, autowrap, origin_mode, insert_mode, app_cursor;
    int top, bottom;   // scroll region, inclusive
    VTCell pen;
    bool graphics[2];  // G0/G1 hold the DEC line-drawing set
    int shift;         // which of G0/G1 is active
    VTSaved saved, alt_saved;
    uint8_t last_ch;

    VTParserState state;
    int params[VT100_MAX_PARAMS];
    int param_count;
    char prefix, intermediate;
    uint8_t charset_slot;

    uint8_t utf8[4];
    int utf8_len, utf8_need;
    bool utf8_seen; // the host has definitely sent UTF-8

    VTReplyCallback on_reply;
    void* user_data;
} VT100Context;

void vt100_init(VT100Context* vt, int cols, int rows, VTReplyCallback on_reply, void* user_data);
void vt100_reset(VT100Context* vt);
void vt100_resize(VT100Context* vt, int cols, int rows);
void vt100_write(VT100Context* vt, const char* data, size_t len);
// A row as currently viewed, allowing for scrollback.
const VTCell* vt100_view_row(const VT100Context* vt, int row);
void vt100_scroll_view(VT100Context* vt, int lines); // positive looks further back

#endif
