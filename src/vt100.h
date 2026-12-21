#ifndef VT100_H
#define VT100_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define VT100_MAX_COLS 100
#define VT100_MAX_ROWS 40
#define VT100_HISTORY_ROWS 200

typedef struct {
    char ch;
    uint8_t bold : 1;
    uint8_t inverse : 1;
    uint8_t underline : 1;
} VTCell;

typedef enum {
    VT_STATE_TEXT,
    VT_STATE_ESC,
    VT_STATE_CSI,
    VT_STATE_CSI_QUESTION
} VTParserState;

typedef struct {
    uint16_t cols;
    uint16_t rows;
    VTCell cells[VT100_MAX_ROWS][VT100_MAX_COLS];

    // Scrollback: lines pushed off the top of the visible grid are kept here
    // (as a ring buffer) so the crank can scroll back to view past output.
    VTCell history[VT100_HISTORY_ROWS][VT100_MAX_COLS];
    uint16_t history_head;
    uint16_t history_count;
    uint16_t scroll_offset; // 0 = live view; >0 = scrolled back N lines

    uint16_t cursor_x;
    uint16_t cursor_y;
    bool cursor_visible;
    uint16_t saved_cursor_x;
    uint16_t saved_cursor_y;

    // Current cell formatting state
    uint8_t current_bold : 1;
    uint8_t current_inverse : 1;
    uint8_t current_underline : 1;

    // Parser state
    VTParserState parser_state;
    int params[16];
    int param_count;
    char current_param[16];
    size_t param_idx;
} VT100Context;

void vt100_init(VT100Context* vt, uint16_t cols, uint16_t rows);
void vt100_resize(VT100Context* vt, uint16_t cols, uint16_t rows);
void vt100_clear(VT100Context* vt);
void vt100_write(VT100Context* vt, const char* data, size_t len);
const VTCell* vt100_get_cell(VT100Context* vt, uint16_t row, uint16_t col);
void vt100_set_scroll_offset(VT100Context* vt, uint16_t offset);
uint16_t vt100_get_history_count(VT100Context* vt);

#endif // VT100_H
