// Identity map A11 RAM as cacheable for the decoder and the debug UART as device
// memory. The raw boot handoff enters with stage-1 translation disabled.
#include <stdint.h>
static uint64_t table[2048] __attribute__((aligned(16384)));
enum { block_shift = 25 };
static int map_range(uint64_t base, uint64_t size, uint64_t attrs) {
    if (!size || base >= (1ull<<36) || size > (1ull<<36)-base) return -1;
    for (unsigned i = base>>block_shift; i <= (base+size-1)>>block_shift; i++)
        table[i] = ((uint64_t)i << block_shift) | attrs | (1u<<10) | 1;
    return 0;
}

int chat_enable_cache(uint64_t ram, uint64_t size, uint64_t fb, uint64_t fb_size) {
    uint64_t ctl;
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(ctl));
    if (ctl & 1) return 0;
    if (map_range(fb,fb_size,0) || map_range(ram,size,(3u<<8)|4) ||
        map_range(0x22e600000ull,4,0)) return -1;
    uint64_t tcr = (2ull<<32) | (1u<<23) | (2u<<14) | (3u<<12) | (1u<<10) | (1u<<8) | 28;
    __asm__ volatile("dsb sy\nmsr mair_el1, %0\nmsr tcr_el1, %1\nmsr ttbr0_el1, %2\nisb\n"
                     "tlbi vmalle1\ndsb sy\nisb\nmsr sctlr_el1, %3\nisb"
                     :: "r"(0xff00ull),"r"(tcr),"r"((uintptr_t)table),
                        "r"(ctl | (1u<<12) | 5u) : "memory");
    return 0;
}
