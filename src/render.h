#ifndef RENDER_H
#define RENDER_H

#include "vt100.h"
#include "teletext.h"

#define SCREEN_W 400
#define SCREEN_H 240
#define SCREEN_STRIDE 52

typedef struct {
    int height;    // draw only the top part of the screen (the keyboard has the rest)
    int width;     // likewise the left part, beside the system keyboard
    bool blink_on; // current phase for flashing text and the cursor
} RenderOptions;

// Called with each range of pixel rows that changed.
typedef void (*RenderDirtyCallback)(int first, int last);

void render_vt100(const VT100Context* vt, uint8_t* frame, RenderOptions opt, RenderDirtyCallback dirty);
void render_teletext(const TeletextContext* tt, uint8_t* frame, RenderOptions opt, RenderDirtyCallback dirty);

#endif
