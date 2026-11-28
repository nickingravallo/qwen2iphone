#pragma once
#include "infer.h"

enum { chat_context = 128, chat_reply_limit = 48 };
typedef void (*ChatOutput)(const uint8_t *, unsigned);
int chat_enable_cache(uint64_t ram, uint64_t size, uint64_t fb, uint64_t fb_size);
int chat_init(const WeightMap *map);
void chat_reset(void);
typedef struct { unsigned tokens; uint64_t ticks, frequency; } ChatStats;
int chat_turn(const unsigned *input, unsigned count, ChatOutput user, ChatOutput reply, ChatStats *stats);
void chat_console(const WeightMap *map, ChatOutput display, void (*log)(const char *));
