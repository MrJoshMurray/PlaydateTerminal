#ifndef TELNET_H
#define TELNET_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define TELNET_IAC  255
#define TELNET_DONT 254
#define TELNET_DO   253
#define TELNET_WONT 252
#define TELNET_WILL 251
#define TELNET_SB   250
#define TELNET_GA   249
#define TELNET_EL   248
#define TELNET_EC   247
#define TELNET_AYT  246
#define TELNET_AO   245
#define TELNET_IP   244
#define TELNET_BRK  243
#define TELNET_DM   242
#define TELNET_NOP  241
#define TELNET_SE   240

#define TELNET_OPT_ECHO          1
#define TELNET_OPT_SUPPRESS_GA   3
#define TELNET_OPT_TERMINAL_TYPE 24
#define TELNET_OPT_NAWS          31

typedef enum {
    TELNET_STATE_DATA,
    TELNET_STATE_IAC,
    TELNET_STATE_WILL,
    TELNET_STATE_WONT,
    TELNET_STATE_DO,
    TELNET_STATE_DONT,
    // Subnegotiation is handled through the following two states.
    TELNET_STATE_SB_DATA,
    TELNET_STATE_SB_IAC
} TelnetState;

typedef void (*TelnetDataCallback)(const char* data, size_t len, void* user_data);
typedef void (*TelnetSendCallback)(const char* data, size_t len, void* user_data);

typedef struct {
    TelnetState state;
    uint8_t current_opt;
    uint8_t sb_buffer[256];
    size_t sb_len;
    uint16_t cols;
    uint16_t rows;
    TelnetDataCallback on_data;
    TelnetSendCallback on_send;
    void* user_data;
} TelnetContext;

void telnet_init(TelnetContext* ctx, uint16_t cols, uint16_t rows,
                 TelnetDataCallback on_data, TelnetSendCallback on_send, void* user_data);
void telnet_process_bytes(TelnetContext* ctx, const uint8_t* bytes, size_t len);
void telnet_send_user_text(TelnetContext* ctx, const char* text, size_t len);
void telnet_send_naws(TelnetContext* ctx, uint16_t cols, uint16_t rows);

#endif // TELNET_H
