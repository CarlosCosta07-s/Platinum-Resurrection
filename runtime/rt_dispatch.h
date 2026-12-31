#ifndef PLAT_RT_DISPATCH_H
#define PLAT_RT_DISPATCH_H
#include "rt.h"

typedef struct RtEntry {
    uint32_t pc;
    uint32_t thumb;
    void (*fn)(Cpu *);
} RtEntry;

typedef struct RtChunk {
    const char *segment;          /* "arm9", "itcm", "ov000"... */
    uint32_t start, end;          /* faixa de endereços do segmento */
    const RtEntry *entries;
    const unsigned *count;
} RtChunk;

extern const RtChunk rt_chunks[];
extern const unsigned rt_chunk_count;

/* Gancho do hospedeiro, chamado antes de cada desvio; devolve 1 se tratou. */
extern int (*rt_intercept)(Cpu *cpu);
/* Ativa um overlay e desativa os que ocupam os mesmos endereços. */
void rt_load_overlay(const char *segment);
/* Executa até halted != 0 ou até `max_transfers` desvios. */
void rt_run(Cpu *cpu, unsigned long max_transfers);
#endif
