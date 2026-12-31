/* Boot sem janela: executa o ARM9 recompilado e conta até onde ele chega. */
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "host.h"

#define TRACE 16

static struct Sym { uint32_t addr; char seg[8]; char name[96]; } *syms;
static size_t nsyms;

int sym_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 0; }
    struct Sym s;
    size_t cap = 0;
    while (fscanf(f, "%x %7s %95s", &s.addr, s.seg, s.name) == 3) {
        if (nsyms == cap) {
            cap = cap ? cap * 2 : 4096;
            syms = realloc(syms, cap * sizeof *syms);
            if (!syms) abort();
        }
        syms[nsyms++] = s;
    }
    fclose(f);
    return nsyms > 0;
}

uint32_t sym_addr(const char *name)
{
    for (size_t i = 0; i < nsyms; i++)
        if (syms[i].seg[0] != 'o' && !strcmp(syms[i].name, name)) return syms[i].addr;
    return 0;
}

const char *sym_name(uint32_t addr)    /* NULL se não for início de função */
{
    size_t lo = 0, hi = nsyms;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (syms[mid].addr < addr) lo = mid + 1; else hi = mid;
    }
    return lo < nsyms && syms[lo].addr == addr ? syms[lo].name : NULL;
}

/* registro das últimas funções e das funções vistas pela primeira vez */
static uint32_t ring[TRACE];
static unsigned long transfers, distinct;
static uint8_t seen[0x400000 / 2 / 8];
static int verbose;

static int intercept(Cpu *s)
{
    const char *name = sym_name(s->pc);
    transfers++;
    if (name) {
        if (ring[(distinct + TRACE - 1) % TRACE] != s->pc) ring[distinct++ % TRACE] = s->pc;
        uint32_t bit = (s->pc & 0x3FFFFF) >> 1;
        if (!(seen[bit / 8] >> (bit % 8) & 1)) {
            seen[bit / 8] |= (uint8_t)(1 << (bit % 8));
            if (verbose) printf("  %08X %s\n", s->pc, name);
        }
    }
    return hle_dispatch(s);
}

static Cpu cpu;

static void report(const Cpu *s)
{
    static const char *why[] = { "limite de desvios atingido", "parada pedida",
                                 "destino desconhecido", "instrução não suportada" };
    unsigned long unique = 0;
    for (size_t i = 0; i < sizeof seen; i++)
        for (int b = 0; b < 8; b++) unique += seen[i] >> b & 1;
    printf("parou: %s em %08X (lr=%08X) após %lu desvios, %lu funções distintas\n",
           why[s->halted], s->pc, s->r[14], transfers, unique);
    printf("quadros simulados: %lu\n", hle_frames);
    printf("últimas funções:\n");
    for (unsigned long i = distinct > TRACE ? distinct - TRACE : 0; i < distinct; i++)
        printf("  %08X %s\n", ring[i % TRACE], sym_name(ring[i % TRACE]));
    fflush(stdout);
}

/* o jogo pode ficar preso num laço que nunca volta ao despachante */
static void watchdog(int sig)
{
    (void)sig;
    printf("vigia: sem terminar no tempo limite (provável espera por hardware)\n");
    report(&cpu);
    _exit(3);
}

int main(int argc, char **argv)
{
    const char *extract = argc > 1 ? argv[1] : "extract";
    const char *names = argc > 2 ? argv[2] : "generated/names.tsv";
    unsigned long limit = argc > 3 ? strtoul(argv[3], 0, 0) : 20000000ul;
    verbose = getenv("PLAT_TRACE") != NULL;
    if (!sym_load(names) || !mem_init(extract)) return 2;
    hle_init();
    const char *rom = getenv("PLAT_ROM");
    if (!hle_load_rom(rom ? rom : "platinum.nds")) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, watchdog);
    alarm(120);

    cpu.ctrl = 0xD3;               /* SVC, interrupções desligadas */
    cpu.pc = 0x02000800u;
    rt_intercept = intercept;
    rt_run(&cpu, limit);

    report(&cpu);
    return 0;
}
