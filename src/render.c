#include "render.h"
#include "fonts.h"
#include <string.h>

// Each text row is composed here first and copied to the screen only if it
// differs, so an idle screen costs almost nothing to keep up.
#define MAX_CELL_H 13
static uint8_t rowbuf[MAX_CELL_H][SCREEN_W / 8 + 4];

// OR the top `w` bits of a 16-bit value into a pixel row at x.
static inline void put_bits(uint8_t* row, int x, uint16_t bits) {
    uint32_t v = ((uint32_t)bits << 16) >> (x & 7);
    row += x >> 3;
    row[0] |= (uint8_t)(v >> 24);
    row[1] |= (uint8_t)(v >> 16);
    row[2] |= (uint8_t)(v >> 8);
}

static void flush_row(uint8_t* frame, int y, int h, int limit, RenderDirtyCallback dirty) {
    int first = -1, last = -1;
    for (int i = 0; i < h && y + i < limit; i++) {
        uint8_t* dst = frame + (y + i) * SCREEN_STRIDE;
        if (memcmp(dst, rowbuf[i], SCREEN_W / 8) != 0) {
            memcpy(dst, rowbuf[i], SCREEN_W / 8);
            if (first < 0) first = y + i;
            last = y + i;
        }
    }
    if (first >= 0 && dirty) dirty(first, last);
}

static void clear_below(uint8_t* frame, int y, int limit, RenderDirtyCallback dirty) {
    memset(rowbuf, 0, sizeof(rowbuf));
    for (; y < limit; y += MAX_CELL_H) flush_row(frame, y, MAX_CELL_H, limit, dirty);
}

// First text row to show, so that the cursor stays in view above the keyboard.
static int first_row(int cursor_y, int rows, int cell_h, int height) {
    int fit = height / cell_h;
    if (fit >= rows || cursor_y < fit) return 0;
    return cursor_y - fit + 1;
}

// First column to show, moving in steps so that the text doesn't slide with
// every letter typed.
static int first_col(int cursor_x, int cell_w, int width) {
    int fit = width / cell_w;
    if (width >= SCREEN_W || cursor_x < fit) return 0;
    return (cursor_x - fit + 8) / 8 * 8;
}

// Dither standing in for colour: `tone` runs from 0 (black) to 16 (white). The
// pattern is fixed to the screen, so equal tones join up between cells.
static uint16_t shade(int tone, int x, int y) {
    static const uint8_t bayer[4][4] = {
        { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
    };
    uint16_t bits = 0;
    if (tone >= 16) return 0xFFFF;
    for (int i = 0; i < 4; i++)
        if (bayer[y & 3][(x + i) & 3] < tone) bits |= (uint16_t)(0x8888 >> i);
    return bits;
}

void render_vt100(const VT100Context* vt, uint8_t* frame, RenderOptions opt, RenderDirtyCallback dirty) {
    // How light each ANSI colour is, for block characters.
    static const uint8_t tone[16] = { 0, 7, 11, 12, 5, 8, 12, 16, 6, 10, 14, 16, 8, 11, 15, 16 };
    bool small = vt->cols > 50;
    int w = small ? 5 : 8, h = small ? 10 : 13;
    uint16_t mask = (uint16_t)(0xFFFF << (16 - w));
    int top = vt->scroll_offset ? 0 : first_row(vt->cursor_y, vt->rows, h, opt.height);
    int left = vt->scroll_offset ? 0 : first_col(vt->cursor_x, w, opt.width);
    int y = 0;

    for (int r = top; r < vt->rows && y < opt.height; r++, y += h) {
        const VTCell* cells = vt100_view_row(vt, r);
        memset(rowbuf, 0, sizeof(rowbuf));
        for (int c = left; cells && c < vt->cols; c++) {
            VTCell cell = cells[c];
            int fg = cell.fg, bg = cell.bg, x = (c - left) * w;
            bool bold = (cell.attr & VT_ATTR_BOLD) != 0;
            if (bold && fg < 8) fg |= 8;
            if (cell.attr & VT_ATTR_INVERSE) {
                int t = fg;
                fg = bg;
                bg = t;
            }
            // Shaded characters are a mix of both colours: 25%, 50% and 75%.
            bool shaded = cell.ch >= 0xB0 && cell.ch <= 0xB2;
            bool block = shaded || (cell.ch >= 0xDB && cell.ch <= 0xDF);
            int ink = tone[fg], back = tone[bg];
            if (shaded) {
                int quarters = cell.ch - 0xB0 + 1;
                ink = back = (ink * quarters + back * (4 - quarters) + 2) / 4;
            }
            // Text on any coloured background becomes black on white, so that
            // highlight bars stand out.
            bool paper = !block && bg != 0;
            bool cursor = vt->cursor_visible && opt.blink_on && !vt->scroll_offset
                          && r == vt->cursor_y && c == vt->cursor_x;
            if (cursor) paper = !paper;
            if (cell.ch == ' ' && !paper && !(cell.attr & VT_ATTR_UNDERLINE)) continue;

            const uint16_t* glyph = small ? font_small[cell.ch]
                                  : (bold ? font_large_bold[cell.ch] : font_large[cell.ch]);
            for (int i = 0; i < h; i++) {
                uint16_t bits = (cell.attr & VT_ATTR_CONCEAL) ? 0 : glyph[i];
                if (block) bits = (uint16_t)((bits & shade(ink, x, y + i)) | (~bits & shade(back, x, y + i)));
                if ((cell.attr & VT_ATTR_UNDERLINE) && i == h - 1) bits = mask;
                if (paper) bits = (uint16_t)~bits;
                put_bits(rowbuf[i], x, bits & mask);
            }
        }
        flush_row(frame, y, h, opt.height, dirty);
    }
    if (y < opt.height) clear_below(frame, y, opt.height, dirty);
}

// One pixel row of a 10x10 mosaic cell: 2 columns of 5, 3 bands of 3/4/3.
static uint16_t mosaic_row(uint8_t blocks, bool separated, int line) {
    static const uint8_t band[10] = { 0, 0, 0, 1, 1, 1, 1, 2, 2, 2 };
    if (separated && (line == 2 || line == 6 || line == 9)) return 0;
    int pair = (blocks >> (band[line] * 2)) & 3;
    uint16_t bits = 0;
    if (pair & 1) bits |= separated ? 0xF000 : 0xF800;
    if (pair & 2) bits |= separated ? 0x0780 : 0x07C0;
    return bits;
}

void render_teletext(const TeletextContext* tt, uint8_t* frame, RenderOptions opt, RenderDirtyCallback dirty) {
    // Black, red, green, yellow, blue, magenta, cyan, white
    static const uint8_t tone[8] = { 0, 12, 16, 16, 8, 12, 16, 16 };
    const int w = 10, h = 10;
    const uint16_t mask = 0xFFC0;
    int top = first_row(tt->cursor_y, TELETEXT_ROWS, h, opt.height);
    int left = first_col(tt->cursor_x, w, opt.width);
    int y = 0;

    for (int r = top; r < TELETEXT_ROWS && y < opt.height; r++, y += h) {
        memset(rowbuf, 0, sizeof(rowbuf));
        for (int c = left; c < TELETEXT_COLS; c++) {
            TeletextCell cell = tt->cells[r][c];
            int x = (c - left) * w;
            bool hidden = (cell.conceal && !tt->reveal) || (cell.flash && !opt.blink_on);
            bool paper = cell.bg != 0;
            bool cursor = tt->cursor_visible && opt.blink_on && r == tt->cursor_y && c == tt->cursor_x;

            for (int i = 0; i < h; i++) {
                int line = i;
                if (cell.height == TT_DOUBLE_TOP) line = i / 2;
                else if (cell.height == TT_DOUBLE_BOTTOM) line = 5 + i / 2;

                uint16_t bits = 0;
                if (!hidden && cell.fg != cell.bg) {
                    if (cell.mosaic) {
                        bits = mosaic_row(cell.ch, cell.separated, line);
                        if (!paper) bits &= shade(tone[cell.fg], x, y + i);
                    } else {
                        bits = font_viewdata[(cell.ch & 0x7F) - 0x20][line];
                    }
                }
                if (paper) bits = (uint16_t)~bits;
                if (cursor && i >= h - 2) bits = (uint16_t)~bits;
                put_bits(rowbuf[i], x, bits & mask);
            }
        }
        flush_row(frame, y, h, opt.height, dirty);
    }
    if (y < opt.height) clear_below(frame, y, opt.height, dirty);
}
