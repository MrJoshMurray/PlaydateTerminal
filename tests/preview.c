// Renders captured bytes to a PBM image: preview vt80|vt50|viewdata [height [width]] < in > out.pbm
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    static VT100Context v;
    static TeletextContext t;
    static uint8_t frame[SCREEN_H * SCREEN_STRIDE];
    char buf[4096];
    size_t n;
    if (argc < 2) return 1;
    bool viewdata = strcmp(argv[1], "viewdata") == 0, large = strcmp(argv[1], "vt50") == 0;
    vt100_init(&v, large ? 50 : 80, large ? 18 : 24, NULL, NULL);
    teletext_init(&t);
    while ((n = fread(buf, 1, sizeof(buf), stdin)) > 0) {
        if (viewdata) teletext_write(&t, buf, n);
        else vt100_write(&v, buf, n);
    }
    RenderOptions opt = { argc > 2 ? atoi(argv[2]) : SCREEN_H, argc > 3 ? atoi(argv[3]) : SCREEN_W, true };
    if (viewdata) render_teletext(&t, frame, opt, NULL);
    else render_vt100(&v, frame, opt, NULL);
    printf("P4\n%d %d\n", SCREEN_W, SCREEN_H);
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W / 8; x++) putchar(frame[y * SCREEN_STRIDE + x] ^ 0xFF);
    return 0;
}
