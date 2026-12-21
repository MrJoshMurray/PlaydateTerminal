#ifndef TELETEXT_H
#define TELETEXT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

// Viewdata (Prestel, Telstar and friends) uses a 40 x 24 frame.
#define TELETEXT_COLS 40
#define TELETEXT_ROWS 24

enum { TT_NORMAL, TT_DOUBLE_TOP, TT_DOUBLE_BOTTOM };

typedef struct {
    uint8_t ch;          // 0x20-0x7F, or a six-bit block mask when mosaic is set
    uint8_t fg : 3;
    uint8_t bg : 3;
    uint8_t mosaic : 1;
    uint8_t separated : 1;
    uint8_t flash : 1;
    uint8_t conceal : 1;
    uint8_t height : 2;  // TT_*
} TeletextCell;

typedef struct {
    uint8_t raw[TELETEXT_ROWS][TELETEXT_COLS]; // characters, or attributes below 0x20
    TeletextCell cells[TELETEXT_ROWS][TELETEXT_COLS];
    int cursor_x, cursor_y;
    bool cursor_visible;
    bool escape;
    bool reveal;
} TeletextContext;

void teletext_init(TeletextContext* tt);
void teletext_write(TeletextContext* tt, const char* data, size_t len);

#endif
