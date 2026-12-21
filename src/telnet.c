#include "telnet.h"
#include <string.h>

static void send_reply(TelnetContext* ctx, uint8_t cmd, uint8_t opt) {
    uint8_t buf[3] = { TELNET_IAC, cmd, opt };
    if (ctx->on_send) {
        ctx->on_send((const char*)buf, 3, ctx->user_data);
    }
}

void telnet_send_naws(TelnetContext* ctx, uint16_t cols, uint16_t rows) {
    ctx->cols = cols;
    ctx->rows = rows;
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

static void handle_opt_do(TelnetContext* ctx, uint8_t opt) {
    switch (opt) {
        case TELNET_OPT_SUPPRESS_GA:
            send_reply(ctx, TELNET_WILL, opt);
            break;
        case TELNET_OPT_NAWS:
            send_reply(ctx, TELNET_WILL, opt);
            telnet_send_naws(ctx, ctx->cols, ctx->rows);
            break;
        case TELNET_OPT_TERMINAL_TYPE:
            send_reply(ctx, TELNET_WILL, opt);
            break;
        case TELNET_OPT_ECHO:
            send_reply(ctx, TELNET_WONT, opt);
            break;
        default:
            send_reply(ctx, TELNET_WONT, opt);
            break;
    }
}

static void handle_opt_will(TelnetContext* ctx, uint8_t opt) {
    switch (opt) {
        case TELNET_OPT_ECHO:
        case TELNET_OPT_SUPPRESS_GA:
            send_reply(ctx, TELNET_DO, opt);
            break;
        default:
            send_reply(ctx, TELNET_DONT, opt);
            break;
    }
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
                    if (data_len > 0 && ctx->on_data) {
                        ctx->on_data(data_buf, data_len, ctx->user_data);
                        data_len = 0;
                    }
                    ctx->state = TELNET_STATE_IAC;
                } else {
                    data_buf[data_len++] = (char)b;
                    if (data_len >= sizeof(data_buf)) {
                        if (ctx->on_data) ctx->on_data(data_buf, data_len, ctx->user_data);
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
                send_reply(ctx, TELNET_DONT, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_DO:
                handle_opt_do(ctx, b);
                ctx->state = TELNET_STATE_DATA;
                break;

            case TELNET_STATE_DONT:
                send_reply(ctx, TELNET_WONT, b);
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

    if (data_len > 0 && ctx->on_data) {
        ctx->on_data(data_buf, data_len, ctx->user_data);
    }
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
