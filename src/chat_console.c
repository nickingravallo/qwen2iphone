#include "chat.h"
#include "serial.h"

static ChatOutput screen;
static void (*screen_log)(const char *);
static int first_piece;

static void send_text(const char *s) {
    while (*s) serial_transmit(*s++);
}

static void reply_piece(const uint8_t *p, unsigned n) {
    if (first_piece) {
        screen_log("Assistant");
        screen((const uint8_t *)"\n",1);
        first_piece = 0;
    }
    screen(p,n);
    // Fixed-width length preserves embedded newlines and split UTF-8 characters.
    send_text("D");
    for (int shift = 28; shift >= 0; shift -= 4)
        serial_transmit("0123456789abcdef"[(n >> shift) & 15]);
    for (unsigned i = 0; i < n; i++) serial_transmit(p[i]);
}

static char *decimal(char *dst, uint64_t value) {
    if (value >= 10) dst = decimal(dst,value/10);
    *dst++ = '0' + value%10;
    return dst;
}

static void report(const ChatStats *stats) {
    uint64_t tenths = stats->ticks ? stats->tokens*stats->frequency*10/stats->ticks : 0;
    char text[80];
    char *p = decimal(text,stats->tokens);
    for (const char *s = " tokens, "; *s;) *p++ = *s++;
    p = decimal(p,tenths/10);
    *p++ = '.';
    *p++ = '0' + tenths%10;
    for (const char *s = " tokens/s"; *s;) *p++ = *s++;
    *p = 0;
    screen_log(text);
    send_text("STATS ");
    send_text(text);
    send_text("\nEND\n");
}

static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static unsigned parse_ids(const char *s, unsigned *ids) {
    unsigned count = 0;
    while (*s && count < chat_context) {
        unsigned id = 0;
        for (unsigned i = 0; i < 6; i++) {
            char c = *s++;
            if (c >= '0' && c <= '9') id = id*16 + c-'0';
            else if (c >= 'a' && c <= 'f') id = id*16 + c-'a'+10;
            else return 0;
        }
        ids[count++] = id;
    }
    return *s ? 0 : count;
}

void chat_console(const WeightMap *map, ChatOutput display, void (*log)(const char *)) {
    screen = display;
    screen_log = log;
    log("Checking weights");
    if (chat_init(map)) {
        log("Weight validation failed");
        send_text("ERROR weights\n");
        return;
    }
    log("Chat ready. Connect over serial.");
    for (;;) {
        char buf[2+6*chat_context];
        unsigned n = 0, ids[chat_context];
        int overflow = 0;
        int c;
        while ((c = serial_receive()) != '\n') {
            if (c < 0) return;
            if (c == '\r') continue;
            if (n < sizeof(buf)-1 && c > 0) buf[n++] = c;
            else overflow = 1;
        }
        buf[n] = 0;
        if (!overflow && equal(buf,"HELLO")) send_text("QWEN CHAT 1\n");
        else if (!overflow && equal(buf,"RESET")) {
            chat_reset();
            log("New conversation");
            send_text("OK\n");
        } else if (!overflow && buf[0] == 'T') {
            unsigned count = parse_ids(buf+1,ids);
            ChatStats stats;
            first_piece = 1;
            log("You");
            screen((const uint8_t *)"\n",1);
            if (chat_turn(ids,count,screen,reply_piece,&stats)) send_text("ERROR input\n");
            else report(&stats);
        } else send_text("ERROR command\n");
    }
}
