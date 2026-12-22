#include "telnet.h"
// Runs on the Mac: see tests/run.sh
#include "vt100.h"
#include "teletext.h"
#include <stdio.h>
#include <string.h>

static int failures, checks;
static VT100Context v;
static TeletextContext t;
static char replies[64];

static void on_reply(const char* d, size_t n, void* u) { (void)u; strncat(replies, d, n); }

static void check(const char* name, bool ok) {
    checks++;
    if (!ok) { failures++; printf("FAIL %s\n", name); }
}

static void feed(const char* s) {
    replies[0] = 0;
    vt100_init(&v, 20, 4, on_reply, NULL);
    vt100_write(&v, s, strlen(s));
}

static bool row_is(int r, const char* want) {
    for (int c = 0; c < v.cols; c++) {
        uint8_t w = c < (int)strlen(want) ? (uint8_t)want[c] : ' ';
        if (v.cells[r][c].ch != w) return false;
    }
    return true;
}

static void vt(const char* name, const char* input, const char* r0, const char* r1, const char* r2, const char* r3) {
    feed(input);
    check(name, row_is(0, r0) && row_is(1, r1) && row_is(2, r2) && row_is(3, r3));
}

static void tt(const char* s) {
    teletext_init(&t);
    teletext_write(&t, s, strlen(s));
}

static char shown[256], sent[256];
static void on_shown(const char* d, size_t n, void* u) { (void)u; strncat(shown, d, n); }
static void on_sent(const char* d, size_t n, void* u) { (void)u; strncat(sent, d, n); }
static bool typed(TelnetContext* c, const char* keys, const char* want_shown, const char* want_sent) {
    shown[0] = sent[0] = 0;
    for (; *keys; keys++) telnet_type(c, keys, 1);
    return !strcmp(shown, want_shown) && !strcmp(sent, want_sent);
}
static void from_host(TelnetContext* c, const char* d) { telnet_process_bytes(c, (const uint8_t*)d, strlen(d)); }

static void test_typing(void) {
    static TelnetContext c;
    telnet_init(&c, 80, 24, on_shown, on_sent, NULL);
    check("line mode shows and edits typing", typed(&c, "\bg4x\babc", "g4x\b \babc", ""));
    check("Enter sends the line", typed(&c, "\r", "\r\n", "g4abc\r\n"));
    shown[0] = sent[0] = 0;
    telnet_type(&c, "\x1b[A", 3);
    check("cursor keys are not sent in line mode", !shown[0] && !sent[0]);
    from_host(&c, "Password: \xff\xfb\x01");
    check("passwords are hidden", typed(&c, "secrex\bt\r", "", "secret\r\n"));
    from_host(&c, "\xff\xfc\x01");
    check("and typing shows again afterwards", typed(&c, "hi", "hi", ""));
    telnet_reset(&c);
    from_host(&c, "\xff\xfb\x01");
    check("hosts that echo get each key", typed(&c, "a\b\r", "", "a\b\r"));
    telnet_reset(&c);
    typed(&c, "hello\r", "", "");
    from_host(&c, "hello\r\n");
    check("a host that echoes unannounced is noticed", typed(&c, "x\r", "", "x\r"));
}

int main(void) {
    test_typing();
    vt("charset select is swallowed", "\x1b(BHello", "Hello", "", "", "");
    vt("OSC title is swallowed", "\x1b]0;title\x07Hello", "Hello", "", "", "");
    vt("OSC ended by ST", "\x1b]0;title\x1b\\Hello", "Hello", "", "", "");
    vt("insert line", "one\r\ntwo\x1b[1;1H\x1b[LNEW", "NEW", "one", "two", "");
    vt("delete line", "one\r\ntwo\r\nthree\x1b[1;1H\x1b[M", "two", "three", "", "");
    vt("scroll region", "\x1b[4;1Hfoot\x1b[1;2r1\r\n2\r\n3", "2", "3", "", "foot");
    vt("reverse index", "one\x1b[H\x1bMtop", "top", "one", "", "");
    vt("column move", "abc\x1b[10GX", "abc      X", "", "", "");
    vt("delete and insert characters", "abcdef\x1b[1;2H\x1b[2P\x1b[1@-", "a-def", "", "", "");
    vt("erase characters", "abcdef\x1b[1;2H\x1b[2X", "a  def", "", "", "");
    vt("wrap waits for next character", "12345678901234567890\r\nx", "12345678901234567890", "x", "", "");
    vt("long line wraps", "12345678901234567890AB", "12345678901234567890", "AB", "", "");
    vt("scrolls at bottom", "1\r\n2\r\n3\r\n4\r\n5", "2", "3", "4", "5");
    vt("UTF-8 line drawing", "\xe2\x94\x80x", "\xc4x", "", "", "");
    vt("UTF-8 BOM ignored", "\xef\xbb\xbfx", "x", "", "", "");
    vt("raw CP437 box", "\xda\xc4\xbf \xc9\xcd\xbb", "\xda\xc4\xbf \xc9\xcd\xbb", "", "", "");
    vt("UTF-8 lookalikes", "\xc2\xa6\xc3\x80\xc2\xa9", "|Ac", "", "", "");
    vt("raw CP437 tees and corners", "\xc4\xbf\xc4\xb4\xc5\xb3", "\xc4\xbf\xc4\xb4\xc5\xb3", "", "", "");
    vt("UTF-8 once proven", "\xe2\x94\x80\xc5\xbc", "\xc4z", "", "", "");
    vt("DEC line drawing", "\x1b(0lqk\x1b(Bq", "\xda\xc4\xbfq", "", "", "");
    vt("alternate screen restores", "main\x1b[?1049hother\x1b[?1049l!", "main!", "", "", "");
    vt("private CSI ignored", "\x1b[>4;2m\x1b[!_ok", "ok", "", "", "");

    feed("\x1b[7mAB\x1b[0m\x1b[1;1H\x1b[K");
    check("erase clears inverse", v.cells[0][0].attr == 0);
    feed("abc\x1b[6n");
    check("cursor position report", strcmp(replies, "\x1b[1;4R") == 0);
    feed("\x1b[c");
    check("device attributes", strcmp(replies, "\x1b[?1;2c") == 0);
    feed("\x1b[1;38;5;196;44mX\x1b[mY");
    check("colours", (v.cells[0][0].fg & 7) == 1 && v.cells[0][0].bg == 4 && v.cells[0][1].bg == 0);
    feed("1\r\n2\r\n3\r\n4\r\n5");
    vt100_scroll_view(&v, 99);
    check("scrollback", v.scroll_offset == 1 && vt100_view_row(&v, 0)[0].ch == '1');
    // Nonsense must never escape the buffers (run with sanitisers on).
    unsigned seed = 1;
    vt100_init(&v, 80, 24, NULL, NULL);
    teletext_init(&t);
    for (int i = 0; i < 400000; i++) {
        static const char bits[] = "\x1b[;?0123456789HJKLMPX@STrhlmbdG\n\r\t\b";
        seed = seed * 1103515245u + 12345u;
        unsigned x = seed >> 16;
        char c = (x & 3) ? bits[(x >> 2) % (sizeof(bits) - 1)] : (char)(x >> 2);
        vt100_write(&v, &c, 1);
        if (i % 40 == 0) teletext_write(&t, &c, 1);
        if (i % 9973 == 0) vt100_resize(&v, (i & 1) ? 50 : 80, (i & 1) ? 18 : 24);
    }
    check("random input", v.cursor_x < v.cols && v.cursor_y < v.rows);

    tt("A\x1bMBIG");
    check("double height", t.raw[0][1] == 0x0D && t.cells[0][2].height == TT_DOUBLE_TOP
          && t.cells[1][2].height == TT_DOUBLE_BOTTOM && t.cells[1][2].ch == 'B' && t.cells[1][0].ch == ' ');
    tt("AB\x1bHCD");
    check("flash", !t.cells[0][1].flash && t.cells[0][3].flash);
    tt("ABC\x1eX");
    check("home", t.raw[0][0] == 'X' && t.raw[0][1] == 'B');
    tt("AB\x11" "CD");
    check("cursor on", t.cursor_visible && t.raw[0][2] == 'C');
    tt("\x1e\x0bX");
    check("up from top wraps to bottom", t.raw[TELETEXT_ROWS - 1][0] == 'X');
    tt("\x1b" "D\x1b]\x1b" "CHi");
    check("new background", t.cells[0][1].bg == 4 && t.cells[0][3].fg == 3 && t.cells[0][3].bg == 4);
    tt("\x1bQ!\x7f\x1b^\x1bR");
    check("mosaic and hold", t.cells[0][1].mosaic && t.cells[0][1].ch == 1 && t.cells[0][2].ch == 63 && t.cells[0][4].ch == 63);
    tt("\x1b" "A\r\nx");
    check("attributes reset each row", t.cells[1][0].fg == 7);

    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
