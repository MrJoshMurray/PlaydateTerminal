#include "vt100.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static void vt100_push_history(VT100Context* vt, uint16_t row) {
    memcpy(vt->history[vt->history_head], vt->cells[row], sizeof(VTCell) * vt->cols);
    vt->history_head = (vt->history_head + 1) % VT100_HISTORY_ROWS;
    if (vt->history_count < VT100_HISTORY_ROWS) vt->history_count++;
}

static void vt100_scroll_up(VT100Context* vt) {
    vt100_push_history(vt, 0);
    for (uint16_t r = 0; r < vt->rows - 1; r++) {
        memcpy(vt->cells[r], vt->cells[r + 1], sizeof(VTCell) * vt->cols);
    }
    // Clear bottom row
    for (uint16_t c = 0; c < vt->cols; c++) {
        vt->cells[vt->rows - 1][c].ch = ' ';
        vt->cells[vt->rows - 1][c].bold = 0;
        vt->cells[vt->rows - 1][c].inverse = 0;
        vt->cells[vt->rows - 1][c].underline = 0;
    }
}

void vt100_init(VT100Context* vt, uint16_t cols, uint16_t rows) {
    memset(vt, 0, sizeof(VT100Context));
    if (cols > VT100_MAX_COLS) cols = VT100_MAX_COLS;
    if (rows > VT100_MAX_ROWS) rows = VT100_MAX_ROWS;
    vt->cols = cols;
    vt->rows = rows;
    vt->cursor_visible = true;
    vt100_clear(vt);
}

void vt100_resize(VT100Context* vt, uint16_t cols, uint16_t rows) {
    if (cols > VT100_MAX_COLS) cols = VT100_MAX_COLS;
    if (rows > VT100_MAX_ROWS) rows = VT100_MAX_ROWS;
    vt->cols = cols;
    vt->rows = rows;
    if (vt->cursor_x >= cols) vt->cursor_x = cols - 1;
    if (vt->cursor_y >= rows) vt->cursor_y = rows - 1;
}

void vt100_clear(VT100Context* vt) {
    for (uint16_t r = 0; r < VT100_MAX_ROWS; r++) {
        for (uint16_t c = 0; c < VT100_MAX_COLS; c++) {
            vt->cells[r][c].ch = ' ';
            vt->cells[r][c].bold = 0;
            vt->cells[r][c].inverse = 0;
            vt->cells[r][c].underline = 0;
        }
    }
    vt->cursor_x = 0;
    vt->cursor_y = 0;
    vt->scroll_offset = 0;
    vt->parser_state = VT_STATE_TEXT;
}

const VTCell* vt100_get_cell(VT100Context* vt, uint16_t row, uint16_t col) {
    if (row >= vt->rows || col >= vt->cols) return NULL;

    if (vt->scroll_offset == 0) {
        return &vt->cells[row][col];
    }

    // With a scroll offset, the whole view shifts back in time: a screen row
    // that would show cells[row] live now shows what was there `scroll_offset`
    // lines earlier, pulling from the live grid if still in range or from the
    // scrollback history ring buffer otherwise.
    int effective = (int)row - (int)vt->scroll_offset;
    if (effective >= 0) {
        return &vt->cells[effective][col];
    }

    int linesBack = -effective; // 1 = most recently scrolled-off line
    if (linesBack > vt->history_count) return NULL;
    int idx = ((int)vt->history_head - linesBack + VT100_HISTORY_ROWS) % VT100_HISTORY_ROWS;
    return &vt->history[idx][col];
}

void vt100_set_scroll_offset(VT100Context* vt, uint16_t offset) {
    if (offset > vt->history_count) offset = vt->history_count;
    vt->scroll_offset = offset;
}

uint16_t vt100_get_history_count(VT100Context* vt) {
    return vt->history_count;
}

static void push_param(VT100Context* vt) {
    if (vt->param_count < 16) {
        vt->current_param[vt->param_idx] = '\0';
        vt->params[vt->param_count++] = atoi(vt->current_param);
        vt->param_idx = 0;
    }
}

static int get_param(VT100Context* vt, int index, int def_val) {
    if (index < vt->param_count && vt->params[index] != 0) {
        return vt->params[index];
    }
    return def_val;
}

static void handle_sgr(VT100Context* vt) {
    if (vt->param_count == 0) {
        vt->current_bold = 0;
        vt->current_inverse = 0;
        vt->current_underline = 0;
        return;
    }
    for (int i = 0; i < vt->param_count; i++) {
        int code = vt->params[i];
        switch (code) {
            case 0:
                vt->current_bold = 0;
                vt->current_inverse = 0;
                vt->current_underline = 0;
                break;
            case 1:
                vt->current_bold = 1;
                break;
            case 4:
                vt->current_underline = 1;
                break;
            case 7:
                vt->current_inverse = 1;
                break;
            case 22:
                vt->current_bold = 0;
                break;
            case 24:
                vt->current_underline = 0;
                break;
            case 27:
                vt->current_inverse = 0;
                break;
            // High contrast 1-bit monochrome mapping for color codes
            case 30: case 47: case 100: // Black text / white bg
                vt->current_inverse = 1;
                break;
            case 37: case 40: case 97: // White text / black bg
                vt->current_inverse = 0;
                break;
            default:
                break;
        }
    }
}

static void handle_csi_cmd(VT100Context* vt, char cmd) {
    push_param(vt);

    if (vt->parser_state == VT_STATE_CSI_QUESTION) {
        int p1 = get_param(vt, 0, 0);
        if (p1 == 25) { // Cursor show/hide
            if (cmd == 'h') vt->cursor_visible = true;
            else if (cmd == 'l') vt->cursor_visible = false;
        }
        return;
    }

    switch (cmd) {
        case 'A': { // Cursor Up
            int count = get_param(vt, 0, 1);
            if (vt->cursor_y >= count) vt->cursor_y -= count;
            else vt->cursor_y = 0;
            break;
        }
        case 'B': { // Cursor Down
            int count = get_param(vt, 0, 1);
            vt->cursor_y += count;
            if (vt->cursor_y >= vt->rows) vt->cursor_y = vt->rows - 1;
            break;
        }
        case 'C': { // Cursor Forward
            int count = get_param(vt, 0, 1);
            vt->cursor_x += count;
            if (vt->cursor_x >= vt->cols) vt->cursor_x = vt->cols - 1;
            break;
        }
        case 'D': { // Cursor Backward
            int count = get_param(vt, 0, 1);
            if (vt->cursor_x >= count) vt->cursor_x -= count;
            else vt->cursor_x = 0;
            break;
        }
        case 'H':
        case 'f': { // Position
            int row = get_param(vt, 0, 1) - 1;
            int col = get_param(vt, 1, 1) - 1;
            if (row < 0) row = 0;
            if (row >= vt->rows) row = vt->rows - 1;
            if (col < 0) col = 0;
            if (col >= vt->cols) col = vt->cols - 1;
            vt->cursor_y = (uint16_t)row;
            vt->cursor_x = (uint16_t)col;
            break;
        }
        case 'J': { // Erase in Display
            int mode = get_param(vt, 0, 0);
            if (mode == 2) { // Entire screen
                vt100_clear(vt);
            } else if (mode == 0) { // Cursor to end
                for (uint16_t c = vt->cursor_x; c < vt->cols; c++) {
                    vt->cells[vt->cursor_y][c].ch = ' ';
                }
                for (uint16_t r = vt->cursor_y + 1; r < vt->rows; r++) {
                    for (uint16_t c = 0; c < vt->cols; c++) {
                        vt->cells[r][c].ch = ' ';
                    }
                }
            } else if (mode == 1) { // Start to cursor
                for (uint16_t r = 0; r < vt->cursor_y; r++) {
                    for (uint16_t c = 0; c < vt->cols; c++) {
                        vt->cells[r][c].ch = ' ';
                    }
                }
                for (uint16_t c = 0; c <= vt->cursor_x; c++) {
                    vt->cells[vt->cursor_y][c].ch = ' ';
                }
            }
            break;
        }
        case 'K': { // Erase in Line
            int mode = get_param(vt, 0, 0);
            if (mode == 0) { // Cursor to right
                for (uint16_t c = vt->cursor_x; c < vt->cols; c++) {
                    vt->cells[vt->cursor_y][c].ch = ' ';
                }
            } else if (mode == 1) { // Start to cursor
                for (uint16_t c = 0; c <= vt->cursor_x; c++) {
                    vt->cells[vt->cursor_y][c].ch = ' ';
                }
            } else if (mode == 2) { // Entire line
                for (uint16_t c = 0; c < vt->cols; c++) {
                    vt->cells[vt->cursor_y][c].ch = ' ';
                }
            }
            break;
        }
        case 'm': // SGR Formatting
            handle_sgr(vt);
            break;
        case 's': // Save cursor
            vt->saved_cursor_x = vt->cursor_x;
            vt->saved_cursor_y = vt->cursor_y;
            break;
        case 'u': // Restore cursor
            vt->cursor_x = vt->saved_cursor_x;
            vt->cursor_y = vt->saved_cursor_y;
            break;
        default:
            break;
    }
}

static void put_char(VT100Context* vt, char c) {
    if (vt->cursor_x >= vt->cols) {
        vt->cursor_x = 0;
        vt->cursor_y++;
        if (vt->cursor_y >= vt->rows) {
            vt100_scroll_up(vt);
            vt->cursor_y = vt->rows - 1;
        }
    }
    VTCell* cell = &vt->cells[vt->cursor_y][vt->cursor_x];
    cell->ch = c;
    cell->bold = vt->current_bold;
    cell->inverse = vt->current_inverse;
    cell->underline = vt->current_underline;
    vt->cursor_x++;
}

void vt100_write(VT100Context* vt, const char* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        char c = data[i];

        switch (vt->parser_state) {
            case VT_STATE_TEXT:
                if (c == 0x1B) { // ESC
                    vt->parser_state = VT_STATE_ESC;
                } else if (c == '\r') {
                    vt->cursor_x = 0;
                } else if (c == '\n') {
                    vt->cursor_y++;
                    if (vt->cursor_y >= vt->rows) {
                        vt100_scroll_up(vt);
                        vt->cursor_y = vt->rows - 1;
                    }
                } else if (c == '\b') {
                    if (vt->cursor_x > 0) vt->cursor_x--;
                } else if (c == '\t') {
                    vt->cursor_x = (vt->cursor_x + 8) & ~7;
                    if (vt->cursor_x >= vt->cols) vt->cursor_x = vt->cols - 1;
                } else if ((unsigned char)c >= 32) {
                    put_char(vt, c);
                }
                break;

            case VT_STATE_ESC:
                if (c == '[') {
                    vt->parser_state = VT_STATE_CSI;
                    vt->param_count = 0;
                    vt->param_idx = 0;
                    vt->current_param[0] = '\0';
                } else if (c == '7') { // Save cursor
                    vt->saved_cursor_x = vt->cursor_x;
                    vt->saved_cursor_y = vt->cursor_y;
                    vt->parser_state = VT_STATE_TEXT;
                } else if (c == '8') { // Restore cursor
                    vt->cursor_x = vt->saved_cursor_x;
                    vt->cursor_y = vt->saved_cursor_y;
                    vt->parser_state = VT_STATE_TEXT;
                } else {
                    vt->parser_state = VT_STATE_TEXT;
                }
                break;

            case VT_STATE_CSI:
            case VT_STATE_CSI_QUESTION:
                if (c == '?' && vt->param_count == 0 && vt->param_idx == 0) {
                    vt->parser_state = VT_STATE_CSI_QUESTION;
                } else if (c >= '0' && c <= '9') {
                    if (vt->param_idx < sizeof(vt->current_param) - 1) {
                        vt->current_param[vt->param_idx++] = c;
                    }
                } else if (c == ';') {
                    push_param(vt);
                } else {
                    handle_csi_cmd(vt, c);
                    vt->parser_state = VT_STATE_TEXT;
                }
                break;
        }
    }
}
