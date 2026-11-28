#include "serial.h"
#include <stdint.h>
#ifdef HOST_SERIAL_TEST
#include <stdio.h>
int serial_receive(void) { return getchar(); }
void serial_transmit(char c) { putchar(c); }
#else
// 9phone's A11 debug UART. The handoff must preserve the port configuration.
static volatile uint32_t *const uart = (volatile uint32_t *)(uintptr_t)0x22e600000ull;
int serial_receive(void) {
    while (!(uart[0x10/4] & 1u)) {}
    return uart[0x24/4] & 255;
}
void serial_transmit(char c) {
    while (!(uart[0x10/4] & 4u)) {}
    uart[0x20/4] = (uint8_t)c;
}
#endif

static void line(VisualLog log, const char *s) {
    log(s);
    while (*s) serial_transmit(*s++);
    serial_transmit('\r');
    serial_transmit('\n');
}

static int same(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

void serial_console(VisualLog log) {
    char command[24];
    unsigned length = 0;
    int overflow = 0;
    log("Waiting for serial");
    log("Press Enter in the serial terminal");
    int c = serial_receive();
    if (c < 0) return;
    log("Serial connected");
    line(log,"Ready. Commands: ping, status");
    for (;;) {
        if (c == '\r' || c == '\n') {
            command[length] = 0;
            if (length) log(command);
            if (overflow) line(log,"Command too long");
            else if (same(command,"ping")) line(log,"pong");
            else if (same(command,"status")) line(log,"Serial active. USB receiver unavailable. Weights unloaded.");
            else if (length) line(log,"Commands: ping, status");
            length = 0;
            overflow = 0;
        } else if (c >= 32 && c < 127) {
            if (length + 1 < sizeof(command)) command[length++] = (char)c;
            else overflow = 1;
        }
        c = serial_receive();
        if (c < 0) return;
    }
}
