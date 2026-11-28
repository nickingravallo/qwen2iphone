#pragma once
typedef void (*VisualLog)(const char *message);
void serial_console(VisualLog log);
int serial_receive(void);
void serial_transmit(char c);
