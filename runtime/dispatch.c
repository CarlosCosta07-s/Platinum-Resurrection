/* Despachante: leva cpu->pc até a função C recompilada correspondente. */
#include <stdlib.h>
#include <string.h>
#include "rt_dispatch.h"

#define MAX_CHUNKS 512
static unsigned char active[MAX_CHUNKS];
static RtEntry *sorted[MAX_CHUNKS];
static int ready;

#define CACHE 65536
static struct { uint32_t key; void (*fn)(Cpu *); } cache[CACHE];
int (*rt_intercept)(Cpu *);

static int by_pc(const void *a, const void *b)
{
    const RtEntry *x = a, *y = b;
    if (x->pc != y->pc) return x->pc < y->pc ? -1 : 1;
    return (int)x->thumb - (int)y->thumb;
}

static void init(void)
{
    for (unsigned i = 0; i < rt_chunk_count && i < MAX_CHUNKS; i++) {
        unsigned n = *rt_chunks[i].count;
        sorted[i] = malloc(n * sizeof(RtEntry) + 1);
        if (!sorted[i]) abort();
        memcpy(sorted[i], rt_chunks[i].entries, n * sizeof(RtEntry));
        qsort(sorted[i], n, sizeof(RtEntry), by_pc);
        active[i] = rt_chunks[i].segment[0] != 'o';   /* overlays começam fora */
    }
    ready = 1;
}

void rt_load_overlay(const char *segment)
{
    if (!ready) init();
    for (unsigned i = 0; i < rt_chunk_count; i++) {
        if (strcmp(rt_chunks[i].segment, segment)) continue;
        for (unsigned j = 0; j < rt_chunk_count; j++)
            if (rt_chunks[j].segment[0] == 'o' && rt_chunks[j].start < rt_chunks[i].end &&
                rt_chunks[i].start < rt_chunks[j].end && strcmp(rt_chunks[j].segment, segment))
                active[j] = 0;
        active[i] = 1;
    }
    memset(cache, 0, sizeof cache);
}

void rt_run(Cpu *cpu, unsigned long max_transfers)
{
    if (!ready) init();
    while (!cpu->halted && max_transfers--) {
        if (rt_intercept && rt_intercept(cpu)) continue;
        uint32_t id = cpu->pc | cpu->thumb, slot = (cpu->pc >> 1) & (CACHE - 1);
        if (cache[slot].key == id && cache[slot].fn) { cache[slot].fn(cpu); continue; }
        RtEntry key = { cpu->pc, cpu->thumb, 0 };
        const RtEntry *hit = 0;
        for (unsigned i = 0; i < rt_chunk_count && !hit; i++)
            if (active[i] && cpu->pc >= rt_chunks[i].start && cpu->pc < rt_chunks[i].end)
                hit = bsearch(&key, sorted[i], *rt_chunks[i].count, sizeof(RtEntry), by_pc);
        if (!hit) { cpu->halted = RT_HALT_UNKNOWN_PC; return; }
        cache[slot].key = id;
        cache[slot].fn = hit->fn;
        hit->fn(cpu);
    }
}
