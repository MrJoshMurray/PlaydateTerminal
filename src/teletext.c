#include "teletext.h"
#include <string.h>

void teletext_init(TeletextContext* tt) {
    memset(tt, 0, sizeof(TeletextContext));
    tt->active = true;
    teletext_clear(tt);
}

void teletext_clear(TeletextContext* tt) {
    for (int r = 0; r < TELETEXT_ROWS; r++) {
        for (int c = 0; c < TELETEXT_COLS; c++) {
            tt->raw_bytes[r][c] = 0x20; // Space
        }
        tt->row_resets[r] = true;
    }
    tt->cursor_x = 0;
    tt->cursor_y = 0;
    teletext_render_page(tt);
}

void teletext_write(TeletextContext* tt, const char* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint8_t b = (uint8_t)data[i] & 0x7F; // 7-bit ASCII

        // Videotex/Prestel-style Viewdata servers send attribute codes as
        // ESC followed by a printable letter (code + 0x40) rather than the
        // bare 0x00-0x1F control byte broadcast Teletext uses. Without this,
        // the attribute letter (e.g. 'B', 'G') leaks into the page as text.
        bool decoded_attribute = false;
        if (tt->escape_pending) {
            tt->escape_pending = false;
            if (b >= 0x40 && b <= 0x5F) {
                b = b - 0x40;
                decoded_attribute = true;
            }
        } else if (b == 0x1B) {
            tt->escape_pending = true;
            continue;
        }

        if (b == '\r') {
            tt->cursor_x = 0;
        } else if (b == '\n') {
            // Real Videotex/Viewdata terminals don't scroll: the page is a
            // fixed-size frame and the cursor wraps from the bottom row back
            // to the top ("screen roll over"), which servers rely on to take
            // the shortest path when positioning the cursor. Per the real
            // Teletext/Viewdata spec, attributes reset at the start of every
            // new row.
            tt->cursor_y = (tt->cursor_y + 1) % TELETEXT_ROWS;
            tt->row_resets[tt->cursor_y] = true;
        } else if (b == 0x0C && !decoded_attribute) { // Form Feed / Clear screen
            teletext_clear(tt);
        } else if (b == '\b') {
            if (tt->cursor_x > 0) tt->cursor_x--;
        } else {
            if (tt->cursor_x < TELETEXT_COLS && tt->cursor_y < TELETEXT_ROWS) {
                tt->raw_bytes[tt->cursor_y][tt->cursor_x] = b;
                tt->cursor_x++;
                if (tt->cursor_x >= TELETEXT_COLS) {
                    tt->cursor_x = 0;
                    tt->cursor_y = (tt->cursor_y + 1) % TELETEXT_ROWS;
                    // Column-overflow auto-wrap is a real row transition too,
                    // so it resets attributes just like an explicit newline.
                    tt->row_resets[tt->cursor_y] = true;
                }
            }
        }
    }

    teletext_render_page(tt);
}

// Convert character code in Mosaic mode to 6-bit sub-block mask
static uint8_t char_to_mosaic_mask(uint8_t b) {
    // 0x20..0x3F and 0x60..0x7F are mosaic characters
    if ((b >= 0x20 && b <= 0x3F) || (b >= 0x60 && b <= 0x7F)) {
        uint8_t val = b & 0x1F;
        if (b >= 0x60) val |= 0x20;
        // Remap to 6 bits: bit0(TL), bit1(TR), bit2(ML), bit3(MR), bit4(BL), bit5(BR)
        uint8_t mask = 0;
        if (val & 0x01) mask |= (1 << 0);
        if (val & 0x02) mask |= (1 << 1);
        if (val & 0x04) mask |= (1 << 2);
        if (val & 0x08) mask |= (1 << 3);
        if (val & 0x10) mask |= (1 << 4);
        if (val & 0x20) mask |= (1 << 5);
        return mask;
    }
    return 0;
}

void teletext_render_page(TeletextContext* tt) {
    // Attributes reset to defaults at the start of each genuinely new row
    // (explicit newline), matching real spec, but carry over across a
    // column-overflow auto-wrap: Telstar-style Viewdata servers rely on the
    // latter (e.g. a mosaic graphic set near the end of one row continuing
    // into the next without re-sending the color code).
    uint8_t fg = 7; // White alpha text default
    uint8_t bg = 0; // Black background default
    bool mosaic_mode = false;
    bool separated = false;
    bool flash = false;
    bool double_height = false;
    bool concealed = false;
    bool hold_mosaic = false;
    uint8_t last_mosaic_mask = 0;

    for (int r = 0; r < TELETEXT_ROWS; r++) {
        if (tt->row_resets[r]) {
            fg = 7;
            bg = 0;
            mosaic_mode = false;
            separated = false;
            flash = false;
            double_height = false;
            concealed = false;
            hold_mosaic = false;
            last_mosaic_mask = 0;
        }

        for (int c = 0; c < TELETEXT_COLS; c++) {
            uint8_t b = tt->raw_bytes[r][c];
            TeletextCell* cell = &tt->rendered_cells[r][c];

            cell->ch = ' ';
            cell->fg_color = fg;
            cell->bg_color = bg;
            cell->is_mosaic = 0;
            cell->mosaic_mask = 0;
            cell->separated = separated;
            cell->flash = flash;
            cell->double_height = double_height;
            cell->concealed = concealed;

            // Control code / Attribute code handling (0x00 .. 0x1F)
            if (b < 0x20) {
                if (b >= 0x01 && b <= 0x07) { // Alpha Color
                    fg = b;
                    mosaic_mode = false;
                    concealed = false;
                } else if (b == 0x08) {
                    flash = true;
                } else if (b == 0x09) {
                    flash = false;
                } else if (b == 0x0C) {
                    double_height = false;
                } else if (b == 0x0D) {
                    double_height = true;
                } else if (b >= 0x11 && b <= 0x17) { // Mosaic Color
                    fg = b - 0x10;
                    mosaic_mode = true;
                    concealed = false;
                } else if (b == 0x18) {
                    concealed = true;
                } else if (b == 0x19) {
                    separated = false; // Contiguous
                } else if (b == 0x1A) {
                    separated = true;  // Separated
                } else if (b == 0x1C) {
                    bg = 0; // Black background
                } else if (b == 0x1D) {
                    bg = fg; // New background becomes current foreground color
                } else if (b == 0x1E) {
                    hold_mosaic = true;
                } else if (b == 0x1F) {
                    hold_mosaic = false;
                }

                if (hold_mosaic && mosaic_mode) {
                    cell->is_mosaic = 1;
                    cell->mosaic_mask = last_mosaic_mask;
                } else {
                    cell->ch = ' ';
                }
            } else {
                // Printable characters (0x20 .. 0x7F)
                if (mosaic_mode && (b < 0x40 || b >= 0x60)) {
                    cell->is_mosaic = 1;
                    cell->mosaic_mask = char_to_mosaic_mask(b);
                    last_mosaic_mask = cell->mosaic_mask;
                } else {
                    cell->ch = (char)b;
                }
            }
        }
    }
}

const TeletextCell* teletext_get_cell(TeletextContext* tt, uint16_t row, uint16_t col) {
    if (row >= TELETEXT_ROWS || col >= TELETEXT_COLS) return NULL;
    return &tt->rendered_cells[row][col];
}
