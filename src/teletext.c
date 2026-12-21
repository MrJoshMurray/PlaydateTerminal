#include "teletext.h"
#include <string.h>

static void clear_page(TeletextContext* tt) {
    memset(tt->raw, ' ', sizeof(tt->raw));
    tt->cursor_x = tt->cursor_y = 0;
    tt->reveal = false;
}

// Works out what each cell looks like. Some attributes apply from their own
// cell ("set-at") and others from the next one ("set-after").
static void decode_page(TeletextContext* tt) {
    bool lower_half = false; // this row is the bottom of a double-height row

    for (int r = 0; r < TELETEXT_ROWS; r++) {
        if (lower_half) {
            for (int c = 0; c < TELETEXT_COLS; c++) {
                TeletextCell* cell = &tt->cells[r][c];
                *cell = tt->cells[r - 1][c];
                if (cell->height == TT_DOUBLE_TOP) {
                    cell->height = TT_DOUBLE_BOTTOM;
                } else { // normal-height text shows only its background here
                    cell->ch = cell->mosaic ? 0 : ' ';
                }
            }
            lower_half = false;
            continue;
        }

        uint8_t fg = 7, bg = 0, held = 0;
        bool mosaic = false, separated = false, held_separated = false;
        bool flash = false, conceal = false, hold = false, dbl = false;

        for (int c = 0; c < TELETEXT_COLS; c++) {
            uint8_t b = tt->raw[r][c];
            TeletextCell cell = { 0 };

            switch (b) { // set-at
                case 0x09: flash = false; break;
                case 0x0C: if (dbl) held = 0; dbl = false; break;
                case 0x18: conceal = true; break;
                case 0x19: separated = false; break;
                case 0x1A: separated = true; break;
                case 0x1C: bg = 0; break;
                case 0x1D: bg = fg; break;
                case 0x1E: hold = true; break;
                default: break;
            }

            cell.fg = fg;
            cell.bg = bg;
            cell.flash = flash;
            cell.conceal = conceal;
            cell.height = dbl ? TT_DOUBLE_TOP : TT_NORMAL;
            cell.separated = separated;
            if (b < 0x20) {
                cell.mosaic = mosaic;
                cell.ch = mosaic ? (hold ? held : 0) : ' ';
                if (mosaic && hold) cell.separated = held_separated;
            } else if (mosaic && (b & 0x20)) {
                cell.mosaic = 1;
                cell.ch = (uint8_t)((b & 0x1F) | ((b & 0x40) >> 1));
                held = cell.ch;
                held_separated = separated;
            } else {
                cell.ch = b;
            }
            tt->cells[r][c] = cell;

            if (b >= 0x01 && b <= 0x07) { // set-after
                fg = b;
                if (mosaic) held = 0;
                mosaic = conceal = false;
            } else if (b >= 0x11 && b <= 0x17) {
                fg = b & 7;
                if (!mosaic) held = 0;
                mosaic = true;
                conceal = false;
            } else if (b == 0x08) {
                flash = true;
            } else if (b == 0x0D && r < TELETEXT_ROWS - 1) {
                if (!dbl) held = 0;
                dbl = lower_half = true;
            } else if (b == 0x1F) {
                hold = false;
            }
        }
    }
}

void teletext_init(TeletextContext* tt) {
    memset(tt, 0, sizeof(*tt));
    clear_page(tt);
    decode_page(tt);
}

static void cursor_right(TeletextContext* tt) {
    if (++tt->cursor_x == TELETEXT_COLS) {
        tt->cursor_x = 0;
        tt->cursor_y = (tt->cursor_y + 1) % TELETEXT_ROWS;
    }
}

void teletext_write(TeletextContext* tt, const char* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint8_t b = (uint8_t)data[i] & 0x7F;

        if (tt->escape) {
            // Attributes arrive as ESC plus a letter, and take up one cell.
            tt->escape = false;
            if (b >= 0x40 && b <= 0x5F) {
                tt->raw[tt->cursor_y][tt->cursor_x] = b - 0x40;
                cursor_right(tt);
                continue;
            }
        }
        // The page is a fixed frame: the cursor wraps round and nothing scrolls.
        switch (b) {
            case 0x08:
                if (--tt->cursor_x < 0) {
                    tt->cursor_x = TELETEXT_COLS - 1;
                    tt->cursor_y = (tt->cursor_y + TELETEXT_ROWS - 1) % TELETEXT_ROWS;
                }
                break;
            case 0x09: cursor_right(tt); break;
            case 0x0A: tt->cursor_y = (tt->cursor_y + 1) % TELETEXT_ROWS; break;
            case 0x0B: tt->cursor_y = (tt->cursor_y + TELETEXT_ROWS - 1) % TELETEXT_ROWS; break;
            case 0x0C: clear_page(tt); break;
            case 0x0D: tt->cursor_x = 0; break;
            case 0x11: tt->cursor_visible = true; break;
            case 0x14: tt->cursor_visible = false; break;
            case 0x1B: tt->escape = true; break;
            case 0x1E: tt->cursor_x = tt->cursor_y = 0; break;
            default:
                if (b >= 0x20) {
                    tt->raw[tt->cursor_y][tt->cursor_x] = b;
                    cursor_right(tt);
                }
                break;
        }
    }
    decode_page(tt);
}
