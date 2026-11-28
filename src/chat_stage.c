// PongoOS owns USB only during staging. Publish a physical WeightMap in the
// raw image before the normal bootr handoff releases its virtual address space.
#include <pongo.h>
#include "infer.h"
#include "segments.h"
#include "chat_image.h"

extern void *alloc_contig(uint32_t size);
extern uint64_t vatophys_static(void *ptr);
extern uint32_t loader_xfer_recv_size;
#define BLOCK_COUNT (sizeof(layout)/sizeof(layout[0]))
_Static_assert(BLOCK_COUNT <= CHAT_BLOCK_SLOTS,"increase image map capacity");
static WeightBlock blocks[BLOCK_COUNT];
static unsigned count;

static void status(const char *cmd, char *args) {
    iprintf("CHAT blocks %u/%u\n",count,(unsigned)BLOCK_COUNT);
}

static void block(const char *cmd, char *args) {
    WeightBlock upload = {loader_xfer_recv_data,loader_xfer_recv_count};
    loader_xfer_recv_count = 0;
    if (!valid_weight_block(count,&upload)) {
        puts("QWEN error: unexpected weight block");
        return;
    }
    void *storage = alloc_contig(upload.size);
    memcpy(storage,upload.data,upload.size);
    cache_clean_and_invalidate(storage,upload.size);
    blocks[count++] = (WeightBlock){(const uint8_t *)vatophys_static(storage),upload.size};
    status(cmd,args);
}

static void bind_image(const char *cmd, char *args) {
    uint64_t *header = (uint64_t *)loader_xfer_recv_data;
    if (count != BLOCK_COUNT || loader_xfer_recv_count < 32+16*CHAT_BLOCK_SLOTS ||
        header[1] != CHAT_MAGIC || header[2] < loader_xfer_recv_count ||
        header[2] > loader_xfer_recv_size) {
        puts("QWEN error: invalid chat image or missing weights");
        return;
    }
    WeightMap *map = (WeightMap *)(header+3);
    map->version = 1;
    map->count = count;
    memcpy(map->blocks,blocks,sizeof(blocks));
    cache_clean_and_invalidate(header,loader_xfer_recv_count);
    puts("CHAT image ready");
}

void module_entry(void) {
    command_register("chat-status","show firmware upload progress",status);
    command_register("chat-block","stage the next weight block",block);
    command_register("chat-bind","attach staged weights to chat firmware",bind_image);
    status(0,0);
}
char *module_name = "qwen-chat-stage";
struct pongo_exports exported_symbols[] = {{0,0}};
