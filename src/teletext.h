#ifndef TELETEXT_H
#define TELETEXT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

// Real Teletext/Viewdata hardware (Prestel, BBC/Electron Mode 7, etc.) uses a
// fixed 40-column x 25-row page; content is authored to wrap within that
// width, so widening this breaks intentional line-wrapping in real pages.
#define TELETEXT_COLS 40
#define TELETEXT_ROWS 25

typedef struct {
    char ch;               // Display character or space
    uint8_t fg_color;      // 0=Black, 1=Red, 2=Green, 3=Yellow, 4=Blue, 5=Magenta, 6=Cyan, 7=White
    uint8_t bg_color;      // 0=Black, 1..7=Color
    uint8_t is_mosaic : 1; // True if mosaic cell
    uint8_t mosaic_mask : 7; // 6-bit sub-block mask (bits 0,1,2,3,4,6)
    uint8_t separated : 1; // Separated mosaic mode
    uint8_t flash : 1;     // Flashing attribute
    uint8_t double_height : 1; // Double height
    uint8_t concealed : 1; // Conceal text
} TeletextCell;

typedef struct {
    uint8_t raw_bytes[TELETEXT_ROWS][TELETEXT_COLS];
    TeletextCell rendered_cells[TELETEXT_ROWS][TELETEXT_COLS];
    uint16_t cursor_x;
    uint16_t cursor_y;
    // True if this row starts a genuinely new row (explicit newline or
    // column-overflow auto-wrap both count, per the real Teletext/Viewdata
    // spec) and should reset serial attributes to defaults.
    bool row_resets[TELETEXT_ROWS];
    bool active;
    bool escape_pending; // True after seeing ESC (0x1B), awaiting the Videotex attribute letter
} TeletextContext;

void teletext_init(TeletextContext* tt);
void teletext_clear(TeletextContext* tt);
void teletext_write(TeletextContext* tt, const char* data, size_t len);
void teletext_render_page(TeletextContext* tt);
const TeletextCell* teletext_get_cell(TeletextContext* tt, uint16_t row, uint16_t col);

#endif // TELETEXT_H
