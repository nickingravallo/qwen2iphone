// Run inside the PongoOS shell so its USB bulk transport stays available.
#include <pongo.h>
#include <malloc.h>
#include "infer.h"
#include "segments.h"

#define BLOCK_COUNT (sizeof(layout) / sizeof(layout[0]))
static WeightMap *model;
static unsigned received;
static int finished;

static void status(const char *cmd, char *args) {
    iprintf("QWEN blocks %u/%u%s\n",received,(unsigned)BLOCK_COUNT,
            finished ? " finished" : "");
}

static void store_block(const char *cmd, char *args) {
    unsigned size = loader_xfer_recv_count;
    loader_xfer_recv_count = 0;
    WeightBlock upload = {loader_xfer_recv_data, size};
    if (received >= BLOCK_COUNT || !valid_weight_block(received,&upload)) {
        puts("QWEN error: unexpected block size or CRC");
        return;
    }
    void *data = memalign(16,size);
    if (!data) {
        puts("QWEN error: insufficient memory");
        return;
    }
    memcpy(data,upload.data,size);
    model->blocks[received++] = (WeightBlock){data,size};
    status(cmd,args);
}

static void emit(const uint8_t *bytes, unsigned length) {
    for (unsigned i = 0; i < length; i++) putchar(bytes[i]);
}

static void run(const char *cmd, char *args) {
    if (finished || received != BLOCK_COUNT) {
        puts("QWEN error: run requires a complete, unused model");
        return;
    }
    puts("Hi how are you\n");
    if (infer_segments(model,emit)) {
        puts("QWEN error: weight validation failed");
        return;
    }
    finished = 1;
    puts("\nQWEN done");
}

void module_entry(void) {
    model = calloc(1,sizeof(*model) + BLOCK_COUNT*sizeof(WeightBlock));
    if (!model) {
        puts("QWEN error: insufficient memory");
        return;
    }
    model->version = 1;
    model->count = BLOCK_COUNT;
    command_register("qwen-status","show model upload progress",status);
    command_register("qwen-block","accept the next USB weight block",store_block);
    command_register("qwen-run","generate the fixed Qwen reply",run);
    status(0,0);
}

char *module_name = "qwen-usb";
struct pongo_exports exported_symbols[] = {{0,0}};
