#include "telnet.h"
#include <string.h>

static void send_reply(TelnetContext* ctx, uint8_t cmd, uint8_t opt) {
    uint8_t buf[3] = { TELNET_IAC, cmd, opt };
    if (ctx->on_send) {
        ctx->on_send((const char*)buf, 3, ctx->user_data);
    }
}

static bool get_bit(const uint8_t* set, uint8_t opt) { return (set[opt >> 3] >> (opt & 7)) & 1; }
static void set_bit(uint8_t* set, uint8_t opt, bool on) {
    if (on) set[opt >> 3] |= (uint8_t)(1 << (opt & 7));
    else set[opt >> 3] &= (uint8_t)~(1 << (opt & 7));
}

static void send_naws(TelnetContext* ctx) {
    uint16_t cols = ctx->cols, rows = ctx->rows;
    uint8_t buf[9] = {
        TELNET_IAC, TELNET_SB, TELNET_OPT_NAWS,
        (uint8_t)(cols >> 8), (uint8_t)(cols & 0xFF),
        (uint8_t)(rows >> 8), (uint8_t)(rows & 0xFF),
        TELNET_IAC, TELNET_SE
    };
    if (ctx->on_send) {
        ctx->on_send((const char*)buf, 9, ctx->user_data);
    }
}

static void send_termtype(TelnetContext* ctx) {
    // IAC SB TERMINAL-TYPE IS "VT100" IAC SE
    const char term[] = "VT100";
    uint8_t buf[64];
    size_t idx = 0;
    buf[idx++] = TELNET_IAC;
    buf[idx++] = TELNET_SB;
    buf[idx++] = TELNET_OPT_TERMINAL_TYPE;
    buf[idx++] = 0; // IS
    memcpy(&buf[idx], term, strlen(term));
    idx += strlen(term);
    buf[idx++] = TELNET_IAC;
    buf[idx++] = TELNET_SE;
    if (ctx->on_send) {
        ctx->on_send((const char*)buf, idx, ctx->user_data);
    }
}

void telnet_init(TelnetContext* ctx, uint16_t cols, uint16_t rows,
                 TelnetDataCallback on_data, TelnetSendCallback on_send, void* user_data) {
    memset(ctx, 0, sizeof(TelnetContext));
    ctx->state = TELNET_STATE_DATA;
    ctx->cols = cols;
    ctx->rows = rows;
    ctx->on_data = on_data;
    ctx->on_send = on_send;
    ctx->user_data = user_data;
}

void telnet_set_size(TelnetContext* ctx, uint16_t cols, uint16_t rows) {
    if (ctx->cols == cols && ctx->rows == rows) return;
    ctx->cols = cols;
    ctx->rows = rows;
    if (get_bit(ctx->local_on, TELNET_OPT_NAWS)) send_naws(ctx);
}

void telnet_reset(TelnetContext* ctx) {
    ctx->state = TELNET_STATE_DATA;
    ctx->sb_len = 0;
    ctx->line_len = ctx->check_echo = 0;
    ctx->sent_line = ctx->host_echoes = false;
    memset(ctx->local_on, 0, sizeof(ctx->local_on));
    memset(ctx->remote_on, 0, sizeof(ctx->remote_on));
    memset(ctx->refused_local, 0, sizeof(ctx->refused_local));
    memset(ctx->refused_remote, 0, sizeof(ctx->refused_remote));
}

static void deliver(TelnetContext* ctx, const char* data, size_t len) {
    if (ctx->check_echo) {
        size_t n = ctx->check_echo;
        // One letter could be a coincidence; a whole line coming back isn't.
        if (n > 1 && len >= n && memcmp(data, ctx->line, n) == 0) ctx->host_echoes = true;
        ctx->check_echo = 0;
    }
    if (ctx->on_data) ctx->on_data(data, len, ctx->user_data);
}

static void handle_opt_do(TelnetContext* ctx, uint8_t opt) {
    bool ok = opt == TELNET_OPT_SUPPRESS_GA || opt == TELNET_OPT_NAWS || opt == TELNET_OPT_TERMINAL_TYPE;
    if (get_bit(ok ? ctx->local_on : ctx->refused_local, opt)) return;
    set_bit(ok ? ctx->local_on : ctx->refused_local, opt, true);
    send_reply(ctx, ok ? TELNET_WILL : TELNET_WONT, opt);
    if (opt == TELNET_OPT_NAWS) send_naws(ctx);
}

static void handle_opt_will(TelnetContext* ctx, uint8_t opt) {
    bool ok = opt == TELNET_OPT_ECHO || opt == TELNET_OPT_SUPPRESS_GA;
    if (get_bit(ok ? ctx->remote_on : ctx->refused_remote, opt)) return;
    set_bit(ok ? ctx->remote_on : ctx->refused_remote, opt, true);
    send_reply(ctx, ok ? TELNET_DO : TELNET_DONT, opt);
}

static void handle_opt_off(TelnetContext* ctx, uint8_t* options, uint8_t cmd, uint8_t opt) {
    if (!get_bit(options, opt)) return;
    set_bit(options, opt, false);
    send_reply(ctx, cmd, opt);
}

static void handle_subnegotiation(TelnetContext* ctx) {
    if (ctx->sb_len > 0 && ctx->sb_buffer[0] == TELNET_OPT_TERMINAL_TYPE) {
        if (ctx->sb_len >= 2 && ctx->sb_buffer[1] == 1) { // SEND
            send_termtype(ctx);
        }
    }
}

void telnet_process_bytes(TelnetContext* ctx, const uint8_t* bytes, size_t len) {
    char data_buf[512];
    size_t data_len = 0;

    // Minimal RFC 854-style Telnet parser:
    // - normal text stays in data_buf
    // - IAC sequences are handled as negotiation/control commands
    // - subnegotiation payloads are buffered until the terminating IAC SE
    for (size_t i = 0; i < len; i++) {
        uint8_t b = bytes[i];

        switch (ctx->state) {
            case TELNET_STATE_DATA:
                if (b == TELNET_IAC) {
                    if (data_len > 0) {
                        deliver(ctx, data_buf, data_len);
                        data_len = 0;
                    }
                    ctx->state = TELNET_STATE_IAC;
                } else {
                    data_buf[data_len++] = (char)b;
                    if (data_len >= sizeof(data_buf)) {
                        deliver(ctx, data_buf, data_len);
                        data_len = 0;
                    }
                }
                break;

            case TELNET_STATE_IAC:
                switch (b) {
                    case TELNET_IAC: // Escaped IAC byte 255
                        data_buf[data_len++] = (char)TELNET_IAC;
                        ctx->state = TELNET_STATE_DATA;
                        break;
                    case TELNET_WILL:
                        ctx->state = TELNET_STATE_WILL;
                        break;
                    case TELNET_WONT:
                        ctx->state = TELNET_STATE_WONT;
                        break;
                    case TELNET_DO:
                        ctx->state = TELNET_STATE_DO;
                        break;
                    case TELNET_DONT:
                        ctx->state = TELNET_STATE_DONT;
                        break;
                    case TELNET_SB:
                        // Subnegotiation starts here; the payload is collected until
                        // an IAC SE terminator is received.
                        ctx->sb_len = 0;
                        ctx->state = TELNET_STATE_SB_DATA;
                        break;
                    default:
                        // Ignore other single-byte IAC commands such as NOP or GA.
                        ctx->state = TELNET_STATE_DATA;
                        break;
                }
                break;

            case TELNET_STATE_WILL:
                handle_opt_will(ctx, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_WONT:
                handle_opt_off(ctx, ctx->remote_on, TELNET_DONT, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_DO:
                handle_opt_do(ctx, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_DONT:
                handle_opt_off(ctx, ctx->local_on, TELNET_WONT, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_SB_DATA:
                if (b == TELNET_IAC) {
                    ctx->state = TELNET_STATE_SB_IAC;
                } else {
                    if (ctx->sb_len < sizeof(ctx->sb_buffer)) {
                        ctx->sb_buffer[ctx->sb_len++] = b;
                    }
                }
                break;

            case TELNET_STATE_SB_IAC:
                if (b == TELNET_SE) {
                    handle_subnegotiation(ctx);
                    ctx->state = TELNET_STATE_DATA;
                } else if (b == TELNET_IAC) {
                    if (ctx->sb_len < sizeof(ctx->sb_buffer)) {
                        ctx->sb_buffer[ctx->sb_len++] = TELNET_IAC;
                    }
                    ctx->state = TELNET_STATE_SB_DATA;
                } else {
                    ctx->state = TELNET_STATE_DATA;
                }
                break;
        }
    }

    if (data_len > 0) deliver(ctx, data_buf, data_len);
}

void telnet_send_user_text(TelnetContext* ctx, const char* text, size_t len) {
    if (!ctx->on_send || len == 0) return;
    
    // Check if IAC escaping is needed
    size_t iac_count = 0;
    for (size_t i = 0; i < len; i++) {
        if ((uint8_t)text[i] == TELNET_IAC) iac_count++;
    }

    if (iac_count == 0) {
        ctx->on_send(text, len, ctx->user_data);
    } else {
        char stack_buf[512];
        size_t idx = 0;
        for (size_t i = 0; i < len; i++) {
            if ((uint8_t)text[i] == TELNET_IAC) {
                stack_buf[idx++] = (char)TELNET_IAC;
                stack_buf[idx++] = (char)TELNET_IAC;
            } else {
                stack_buf[idx++] = text[i];
            }
            if (idx >= sizeof(stack_buf) - 2) {
                ctx->on_send(stack_buf, idx, ctx->user_data);
                idx = 0;
            }
        }
        if (idx > 0) {
            ctx->on_send(stack_buf, idx, ctx->user_data);
        }
    }
}

// A host that echoes says so. If it hasn't, it wants whole lines, shown and
// edited at this end. Once it has had one, echo being turned on only means that
// a password is being asked for, so carry on with lines but don't show them.
bool telnet_line_mode(const TelnetContext* ctx) {
    if (ctx->host_echoes) return false;
    return ctx->sent_line || !get_bit(ctx->remote_on, TELNET_OPT_ECHO);
}

static void show(TelnetContext* ctx, const char* text, size_t len) {
    if (!get_bit(ctx->remote_on, TELNET_OPT_ECHO) && ctx->on_data) ctx->on_data(text, len, ctx->user_data);
}

void telnet_type(TelnetContext* ctx, const char* text, size_t len) {
    if (!telnet_line_mode(ctx)) {
        telnet_send_user_text(ctx, text, len);
        return;
    }
    if (len && text[0] == 0x1B) return; // Esc and cursor keys mean nothing here
    for (size_t i = 0; i < len; i++) {
        char c = text[i];
        if (ctx->check_echo) { // starting a new line
            ctx->check_echo = 0;
            ctx->line_len = 0;
        }
        if (c == '\r') {
            size_t n = ctx->line_len;
            telnet_send_user_text(ctx, ctx->line, n);
            telnet_send_user_text(ctx, "\r\n", 2);
            show(ctx, "\r\n", 2);
            ctx->sent_line = true;
            ctx->line_len = 0;
            ctx->check_echo = n;
        } else if (c == '\b') {
            if (ctx->line_len == 0) continue;
            ctx->line_len--;
            show(ctx, "\b \b", 3);
        } else if ((uint8_t)c < 0x20) {
            telnet_send_user_text(ctx, &c, 1); // Ctrl-C and friends go at once
        } else if (ctx->line_len < sizeof(ctx->line)) {
            ctx->line[ctx->line_len++] = c;
            show(ctx, &c, 1);
        }
    }
}
