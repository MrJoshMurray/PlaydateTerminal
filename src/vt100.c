#include "vt100.h"
#include "cp437.h"
#include <stdio.h>
#include <string.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Erased cells keep the current background colour, as real terminals do.
static VTCell blank(const VT100Context* vt) {
    VTCell c = { ' ', 0, 7, 0 };
    c.bg = vt->pen.bg;
    return c;
}

static void clear_span(VT100Context* vt, int row, int from, int to) {
    VTCell b = blank(vt);
    for (int c = from; c < to; c++) vt->cells[row][c] = b;
}

static void clear_rows(VT100Context* vt, int from, int to) {
    for (int r = from; r < to; r++) clear_span(vt, r, 0, VT100_MAX_COLS);
}

static void scroll_up(VT100Context* vt, int top, int bottom, int n) {
    n = clampi(n, 0, bottom - top + 1);
    if (n == 0) return;
    if (top == 0 && !vt->alt_active) {
        for (int i = 0; i < n; i++) {
            memcpy(vt->history[vt->history_head], vt->cells[i], sizeof(vt->cells[0]));
            vt->history_head = (vt->history_head + 1) % VT100_HISTORY_ROWS;
            if (vt->history_count < VT100_HISTORY_ROWS) vt->history_count++;
            // Hold the view still if the user is reading back.
            if (vt->scroll_offset > 0 && vt->scroll_offset < vt->history_count) vt->scroll_offset++;
        }
    }
    memmove(vt->cells[top], vt->cells[top + n], sizeof(vt->cells[0]) * (size_t)(bottom - top + 1 - n));
    clear_rows(vt, bottom - n + 1, bottom + 1);
}

static void scroll_down(VT100Context* vt, int top, int bottom, int n) {
    n = clampi(n, 0, bottom - top + 1);
    if (n == 0) return;
    memmove(vt->cells[top + n], vt->cells[top], sizeof(vt->cells[0]) * (size_t)(bottom - top + 1 - n));
    clear_rows(vt, top, top + n);
}

static void reset_pen(VT100Context* vt) {
    vt->pen = (VTCell){ ' ', 0, 7, 0 };
}

static void save_cursor(VT100Context* vt, VTSaved* s) {
    s->x = vt->cursor_x;
    s->y = vt->cursor_y;
    s->pen = vt->pen;
    s->graphics[0] = vt->graphics[0];
    s->graphics[1] = vt->graphics[1];
    s->shift = vt->shift;
}

static void restore_cursor(VT100Context* vt, const VTSaved* s) {
    vt->cursor_x = clampi(s->x, 0, vt->cols - 1);
    vt->cursor_y = clampi(s->y, 0, vt->rows - 1);
    vt->pen = s->pen;
    vt->graphics[0] = s->graphics[0];
    vt->graphics[1] = s->graphics[1];
    vt->shift = s->shift;
    vt->wrap_pending = false;
}

void vt100_reset(VT100Context* vt) {
    reset_pen(vt);
    vt->alt_active = false;
    clear_rows(vt, 0, VT100_MAX_ROWS);
    vt->history_head = vt->history_count = vt->scroll_offset = 0;
    vt->cursor_x = vt->cursor_y = 0;
    vt->wrap_pending = false;
    vt->cursor_visible = vt->autowrap = true;
    vt->origin_mode = vt->insert_mode = vt->app_cursor = false;
    vt->top = 0;
    vt->bottom = vt->rows - 1;
    vt->graphics[0] = vt->graphics[1] = false;
    vt->shift = 0;
    vt->last_ch = ' ';
    vt->state = VT_STATE_TEXT;
    vt->utf8_len = vt->utf8_need = 0;
    vt->utf8_seen = false;
    save_cursor(vt, &vt->saved);
    vt->alt_saved = vt->saved;
}

void vt100_init(VT100Context* vt, int cols, int rows, VTReplyCallback on_reply, void* user_data) {
    memset(vt, 0, sizeof(*vt));
    vt->cols = clampi(cols, 1, VT100_MAX_COLS);
    vt->rows = clampi(rows, 1, VT100_MAX_ROWS);
    vt->on_reply = on_reply;
    vt->user_data = user_data;
    vt100_reset(vt);
}

void vt100_resize(VT100Context* vt, int cols, int rows) {
    cols = clampi(cols, 1, VT100_MAX_COLS);
    rows = clampi(rows, 1, VT100_MAX_ROWS);
    if (cols == vt->cols && rows == vt->rows) return;
    // Keep the cursor's line on screen when getting shorter.
    if (vt->cursor_y >= rows) {
        int excess = vt->cursor_y - rows + 1;
        scroll_up(vt, 0, vt->rows - 1, excess);
        vt->cursor_y -= excess;
    }
    vt->cols = cols;
    vt->rows = rows;
    vt->cursor_x = clampi(vt->cursor_x, 0, cols - 1);
    vt->wrap_pending = false;
    vt->top = 0;
    vt->bottom = rows - 1;
    vt->scroll_offset = 0;
}

const VTCell* vt100_view_row(const VT100Context* vt, int row) {
    int r = row - vt->scroll_offset;
    if (r >= 0) return vt->cells[r];
    if (-r > vt->history_count) return NULL;
    return vt->history[(vt->history_head + r + VT100_HISTORY_ROWS) % VT100_HISTORY_ROWS];
}

void vt100_scroll_view(VT100Context* vt, int lines) {
    vt->scroll_offset = clampi(vt->scroll_offset + lines, 0, vt->alt_active ? 0 : vt->history_count);
}

static void line_feed(VT100Context* vt) {
    if (vt->cursor_y == vt->bottom) scroll_up(vt, vt->top, vt->bottom, 1);
    else if (vt->cursor_y < vt->rows - 1) vt->cursor_y++;
}

static void reverse_line_feed(VT100Context* vt) {
    if (vt->cursor_y == vt->top) scroll_down(vt, vt->top, vt->bottom, 1);
    else if (vt->cursor_y > 0) vt->cursor_y--;
}

static void put_cell(VT100Context* vt, uint8_t ch) {
    if (vt->wrap_pending) {
        vt->wrap_pending = false;
        vt->cursor_x = 0;
        line_feed(vt);
    }
    VTCell* row = vt->cells[vt->cursor_y];
    if (vt->insert_mode) {
        memmove(&row[vt->cursor_x + 1], &row[vt->cursor_x], sizeof(VTCell) * (size_t)(vt->cols - 1 - vt->cursor_x));
    }
    row[vt->cursor_x] = vt->pen;
    row[vt->cursor_x].ch = ch;
    vt->last_ch = ch;
    if (vt->cursor_x < vt->cols - 1) vt->cursor_x++;
    else vt->wrap_pending = vt->autowrap;
}

static int unicode_to_cp437(uint32_t u, bool* approx) {
    *approx = false;
    if (u >= 32 && u < 127) return (int)u;
    int lo = 0, hi = (int)(sizeof(cp437_map) / sizeof(cp437_map[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (cp437_map[mid].uni == u) {
            *approx = cp437_map[mid].approx;
            return cp437_map[mid].cp;
        }
        if (cp437_map[mid].uni < u) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

// BBSs send raw CP437 bytes and modern systems send UTF-8, with nothing to say
// which. Anything that isn't sensible UTF-8 is taken as CP437.
static void flush_raw(VT100Context* vt) {
    int n = vt->utf8_len;
    vt->utf8_len = vt->utf8_need = 0;
    for (int i = 0; i < n; i++) put_cell(vt, vt->utf8[i]);
}

static void put_byte(VT100Context* vt, uint8_t b) {
    static const uint8_t dec[] = { // 0x60..0x7E
        0x04, 0xB1, 'H', 'F', 'C', 'L', 0xF8, 0xF1, 'N', 'V', 0xD9, 0xBF, 0xDA, 0xC0, 0xC5, 0xC4,
        0xC4, 0xC4, 0xC4, 0xC4, 0xC3, 0xB4, 0xC1, 0xC2, 0xB3, 0xF3, 0xF2, 0xE3, '=', 0x9C, 0xFA
    };
    if (vt->utf8_need) {
        if ((b & 0xC0) == 0x80) {
            vt->utf8[vt->utf8_len++] = b;
            if (vt->utf8_len < vt->utf8_need) return;
            uint32_t u = vt->utf8[0] & (0x7F >> vt->utf8_need);
            for (int i = 1; i < vt->utf8_need; i++) u = (u << 6) | (vt->utf8[i] & 0x3F);
            bool approx;
            int cp = unicode_to_cp437(u, &approx);
            // Two bytes could also be CP437 line art: C4 BF is a line and a corner.
            bool line_art = b >= 0xB0 && (cp < 0 || approx);
            if (vt->utf8_need == 2 && line_art && !vt->utf8_seen) {
                flush_raw(vt);
                return;
            }
            if (vt->utf8_need == 3 && cp >= 0) vt->utf8_seen = true;
            vt->utf8_len = vt->utf8_need = 0;
            if (u == 0xFEFF || u == 0x200B || u == 0x200D || (u >= 0xFE00 && u <= 0xFE0F)) return;
            put_cell(vt, cp < 0 ? '?' : (uint8_t)cp);
            return;
        }
        flush_raw(vt);
    }
    if (b >= 0xC2 && b <= 0xF4) {
        vt->utf8[0] = b;
        vt->utf8_len = 1;
        vt->utf8_need = b < 0xE0 ? 2 : (b < 0xF0 ? 3 : 4);
        return;
    }
    if (vt->graphics[vt->shift] && b >= 0x60 && b <= 0x7E) b = dec[b - 0x60];
    put_cell(vt, b);
}

static int param(const VT100Context* vt, int i, int def) {
    return (i < vt->param_count && vt->params[i] > 0) ? vt->params[i] : def;
}

static int raw_param(const VT100Context* vt, int i) {
    return i < vt->param_count ? vt->params[i] : 0;
}

// Reduce a 24-bit colour to the nearest of the 16 basics; ample for 1-bit.
static int rgb_to_ansi(int r, int g, int b) {
    int max = r > g ? r : g;
    if (b > max) max = b;
    if (max < 48) return 0;
    int c = (r * 2 > max ? 1 : 0) | (g * 2 > max ? 2 : 0) | (b * 2 > max ? 4 : 0);
    if (c == 7 && max < 160) return 8;
    return max > 200 ? c | 8 : c;
}

static int indexed_to_ansi(int n) {
    static const int level[] = { 0, 95, 135, 175, 215, 255 };
    if (n < 16) return n < 0 ? 0 : n;
    if (n >= 232) {
        int v = 8 + (n - 232) * 10;
        return rgb_to_ansi(v, v, v);
    }
    n = clampi(n - 16, 0, 215);
    return rgb_to_ansi(level[n / 36], level[(n / 6) % 6], level[n % 6]);
}

static void select_graphics(VT100Context* vt) {
    int n = vt->param_count ? vt->param_count : 1;
    for (int i = 0; i < n; i++) {
        int p = raw_param(vt, i);
        if (p == 0) reset_pen(vt);
        else if (p == 1) vt->pen.attr |= VT_ATTR_BOLD;
        else if (p == 4) vt->pen.attr |= VT_ATTR_UNDERLINE;
        else if (p == 7) vt->pen.attr |= VT_ATTR_INVERSE;
        else if (p == 8) vt->pen.attr |= VT_ATTR_CONCEAL;
        else if (p == 21 || p == 22) vt->pen.attr &= (uint8_t)~VT_ATTR_BOLD;
        else if (p == 24) vt->pen.attr &= (uint8_t)~VT_ATTR_UNDERLINE;
        else if (p == 27) vt->pen.attr &= (uint8_t)~VT_ATTR_INVERSE;
        else if (p == 28) vt->pen.attr &= (uint8_t)~VT_ATTR_CONCEAL;
        else if (p >= 30 && p <= 37) vt->pen.fg = (uint8_t)(p - 30) & 15;
        else if (p == 39) vt->pen.fg = 7;
        else if (p >= 40 && p <= 47) vt->pen.bg = (uint8_t)(p - 40) & 15;
        else if (p == 49) vt->pen.bg = 0;
        else if (p >= 90 && p <= 97) vt->pen.fg = (uint8_t)(p - 82) & 15;
        else if (p >= 100 && p <= 107) vt->pen.bg = (uint8_t)(p - 92) & 15;
        else if (p == 38 || p == 48) {
            int colour = -1;
            if (raw_param(vt, i + 1) == 5) {
                colour = indexed_to_ansi(raw_param(vt, i + 2));
                i += 2;
            } else if (raw_param(vt, i + 1) == 2) {
                colour = rgb_to_ansi(raw_param(vt, i + 2), raw_param(vt, i + 3), raw_param(vt, i + 4));
                i += 4;
            }
            if (colour >= 0) {
                if (p == 38) vt->pen.fg = (uint8_t)colour & 15;
                else vt->pen.bg = (uint8_t)colour & 15;
            }
        }
    }
}

static void use_alt_screen(VT100Context* vt, bool on) {
    if (on == vt->alt_active) return;
    if (on) {
        memcpy(vt->alt_store, vt->cells, sizeof(vt->cells));
        vt->scroll_offset = 0;
        clear_rows(vt, 0, VT100_MAX_ROWS);
    } else {
        memcpy(vt->cells, vt->alt_store, sizeof(vt->cells));
    }
    vt->alt_active = on;
}

static void move_to(VT100Context* vt, int row, int col) {
    int lo = vt->origin_mode ? vt->top : 0;
    int hi = vt->origin_mode ? vt->bottom : vt->rows - 1;
    vt->cursor_y = clampi(row + lo, lo, hi);
    vt->cursor_x = clampi(col, 0, vt->cols - 1);
}

static void set_mode(VT100Context* vt, bool on) {
    for (int i = 0; i < vt->param_count; i++) {
        int p = vt->params[i];
        if (vt->prefix != '?') {
            if (p == 4) vt->insert_mode = on;
            continue;
        }
        switch (p) {
            case 1: vt->app_cursor = on; break;
            case 6: vt->origin_mode = on; move_to(vt, 0, 0); break;
            case 7: vt->autowrap = on; break;
            case 25: vt->cursor_visible = on; break;
            case 47: case 1047: use_alt_screen(vt, on); break;
            case 1049:
                if (on) save_cursor(vt, &vt->alt_saved);
                use_alt_screen(vt, on);
                if (!on) restore_cursor(vt, &vt->alt_saved);
                break;
            default: break;
        }
    }
}

static void reply(VT100Context* vt, const char* text) {
    if (vt->on_reply) vt->on_reply(text, strlen(text), vt->user_data);
}

static void run_csi(VT100Context* vt, uint8_t cmd) {
    if (cmd == 'h' || cmd == 'l') {
        set_mode(vt, cmd == 'h');
        return;
    }
    if (vt->prefix || vt->intermediate) return; // private or unusual: ignore quietly

    int n = param(vt, 0, 1);
    int x = vt->cursor_x, y = vt->cursor_y;
    VTCell* row = vt->cells[y];
    if (cmd != 'm' && cmd != 'n' && cmd != 'c') vt->wrap_pending = false;

    switch (cmd) {
        case 'A': vt->cursor_y = clampi(y - n, y >= vt->top ? vt->top : 0, vt->rows - 1); break;
        case 'B': case 'e': vt->cursor_y = clampi(y + n, 0, y <= vt->bottom ? vt->bottom : vt->rows - 1); break;
        case 'C': case 'a': vt->cursor_x = clampi(x + n, 0, vt->cols - 1); break;
        case 'D': vt->cursor_x = clampi(x - n, 0, vt->cols - 1); break;
        case 'E': vt->cursor_x = 0; vt->cursor_y = clampi(y + n, 0, vt->rows - 1); break;
        case 'F': vt->cursor_x = 0; vt->cursor_y = clampi(y - n, 0, vt->rows - 1); break;
        case 'G': case '`': vt->cursor_x = clampi(n - 1, 0, vt->cols - 1); break;
        case 'd': move_to(vt, n - 1, x); break;
        case 'H': case 'f': move_to(vt, n - 1, param(vt, 1, 1) - 1); break;
        case 'J':
            switch (raw_param(vt, 0)) {
                case 0: clear_span(vt, y, x, vt->cols); clear_rows(vt, y + 1, vt->rows); break;
                case 1: clear_rows(vt, 0, y); clear_span(vt, y, 0, x + 1); break;
                case 2: // ANSI.SYS also homes the cursor, and BBSs rely on it
                    clear_rows(vt, 0, vt->rows);
                    vt->cursor_x = vt->cursor_y = 0;
                    break;
                case 3: vt->history_count = vt->scroll_offset = 0; break;
                default: break;
            }
            break;
        case 'K':
            switch (raw_param(vt, 0)) {
                case 0: clear_span(vt, y, x, vt->cols); break;
                case 1: clear_span(vt, y, 0, x + 1); break;
                case 2: clear_span(vt, y, 0, vt->cols); break;
                default: break;
            }
            break;
        case 'L': if (y >= vt->top && y <= vt->bottom) scroll_down(vt, y, vt->bottom, n); break;
        case 'M':
            if (y >= vt->top && y <= vt->bottom) {
                n = clampi(n, 0, vt->bottom - y + 1);
                memmove(vt->cells[y], vt->cells[y + n], sizeof(vt->cells[0]) * (size_t)(vt->bottom - y + 1 - n));
                clear_rows(vt, vt->bottom - n + 1, vt->bottom + 1);
            }
            break;
        case 'P':
            n = clampi(n, 0, vt->cols - x);
            memmove(&row[x], &row[x + n], sizeof(VTCell) * (size_t)(vt->cols - x - n));
            clear_span(vt, y, vt->cols - n, vt->cols);
            break;
        case '@':
            n = clampi(n, 0, vt->cols - x);
            memmove(&row[x + n], &row[x], sizeof(VTCell) * (size_t)(vt->cols - x - n));
            clear_span(vt, y, x, x + n);
            break;
        case 'X': clear_span(vt, y, x, clampi(x + n, 0, vt->cols)); break;
        case 'S': scroll_up(vt, vt->top, vt->bottom, n); break;
        case 'T': scroll_down(vt, vt->top, vt->bottom, n); break;
        case 'b':
            n = clampi(n, 0, vt->cols * vt->rows);
            while (n-- > 0) put_cell(vt, vt->last_ch);
            break;
        case 'm': select_graphics(vt); break;
        case 'r': {
            int top = param(vt, 0, 1) - 1, bottom = clampi(param(vt, 1, vt->rows) - 1, 0, vt->rows - 1);
            if (top < bottom) {
                vt->top = top;
                vt->bottom = bottom;
                move_to(vt, 0, 0);
            }
            break;
        }
        case 's': save_cursor(vt, &vt->saved); break;
        case 'u': restore_cursor(vt, &vt->saved); break;
        case 'n':
            if (raw_param(vt, 0) == 5) reply(vt, "\x1b[0n");
            else if (raw_param(vt, 0) == 6) {
                char buf[32];
                int base = vt->origin_mode ? vt->top : 0;
                snprintf(buf, sizeof(buf), "\x1b[%d;%dR", y - base + 1, x + 1);
                reply(vt, buf);
            }
            break;
        case 'c': reply(vt, "\x1b[?1;2c"); break; // VT100 with advanced video
        default: break;
    }
}

static void run_control(VT100Context* vt, uint8_t c) {
    switch (c) {
        case '\r': vt->cursor_x = 0; vt->wrap_pending = false; break;
        case '\n': case 0x0B: line_feed(vt); vt->wrap_pending = false; break;
        case 0x0C: // BBSs use form feed to clear the screen
            clear_rows(vt, 0, vt->rows);
            vt->cursor_x = vt->cursor_y = 0;
            vt->wrap_pending = false;
            break;
        case '\b': if (vt->cursor_x > 0) vt->cursor_x--; vt->wrap_pending = false; break;
        case '\t': vt->cursor_x = clampi((vt->cursor_x + 8) & ~7, 0, vt->cols - 1); break;
        case 0x0E: vt->shift = 1; break;
        case 0x0F: vt->shift = 0; break;
        default: break;
    }
}

static void run_escape(VT100Context* vt, uint8_t c) {
    vt->state = VT_STATE_TEXT;
    switch (c) {
        case '[':
            vt->state = VT_STATE_CSI;
            memset(vt->params, 0, sizeof(vt->params));
            vt->param_count = 0;
            vt->prefix = vt->intermediate = 0;
            break;
        case ']': case 'P': case '_': case '^': case 'X': vt->state = VT_STATE_STRING; break;
        case '(': case ')': case '*': case '+': case '#': case '%': case ' ':
            vt->charset_slot = c;
            vt->state = VT_STATE_CHARSET;
            break;
        case '7': save_cursor(vt, &vt->saved); break;
        case '8': restore_cursor(vt, &vt->saved); break;
        case 'D': line_feed(vt); break;
        case 'E': vt->cursor_x = 0; line_feed(vt); break;
        case 'M': reverse_line_feed(vt); break;
        case 'c': vt100_reset(vt); break;
        default: break;
    }
}

void vt100_write(VT100Context* vt, const char* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)data[i];

        if (vt->state == VT_STATE_STRING) {
            if (c == 0x07) vt->state = VT_STATE_TEXT;
            else if (c == 0x1B) vt->state = VT_STATE_STRING_ESC;
            continue;
        }
        if (vt->state == VT_STATE_STRING_ESC) {
            if (c == '\\') vt->state = VT_STATE_TEXT;
            else run_escape(vt, c);
            continue;
        }
        if (c == 0x1B || c < 32) {
            if (vt->utf8_need) flush_raw(vt);
            if (c == 0x1B) vt->state = VT_STATE_ESC;
            else if (c == 0x18 || c == 0x1A) vt->state = VT_STATE_TEXT;
            else run_control(vt, c); // controls act even in the middle of a sequence
            continue;
        }

        switch (vt->state) {
            case VT_STATE_ESC: run_escape(vt, c); break;
            case VT_STATE_CHARSET:
                if (vt->charset_slot == '(') vt->graphics[0] = (c == '0');
                else if (vt->charset_slot == ')') vt->graphics[1] = (c == '0');
                vt->state = VT_STATE_TEXT;
                break;
            case VT_STATE_CSI:
                if (c >= '0' && c <= '9') {
                    if (vt->param_count == 0) vt->param_count = 1;
                    int* p = &vt->params[vt->param_count - 1];
                    if (*p < 10000) *p = *p * 10 + (c - '0');
                } else if (c == ';' || c == ':') {
                    if (vt->param_count == 0) vt->param_count = 1;
                    if (vt->param_count < VT100_MAX_PARAMS) vt->param_count++;
                } else if (c >= '<' && c <= '?') {
                    vt->prefix = (char)c;
                } else if (c < 0x30) {
                    vt->intermediate = (char)c;
                } else {
                    vt->state = VT_STATE_TEXT;
                    run_csi(vt, c);
                }
                break;
            default:
                if (c != 127) put_byte(vt, c);
                break;
        }
    }
}
