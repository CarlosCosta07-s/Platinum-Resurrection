/* Mapa de memória do ARM9 e os poucos registradores já imitados. */
#include <stdlib.h>
#include <string.h>
#include "dsmem.h"
#include "host.h"

static uint8_t main_ram[0x400000], itcm[0x8000], dtcm[0x4000], wram[0x8000];
static uint8_t io[0x2000], pal[0x800], oam[0x800], sink[8];
static uint32_t dtcm_base = 0x027E0000u, vcount;
static uint32_t cp15_dtcm = 0x027E000Au;

uint32_t mem_dtcm_base(void) { return dtcm_base; }

static void unmapped(uint32_t a)
{
    static int shown;
    if (shown++ < 8) fprintf(stderr, "[mem] acesso fora do mapa: %08X\n", a);
}

static uint8_t *at(uint32_t a, unsigned n)
{
    if (a - dtcm_base < sizeof dtcm) return dtcm + ((a - dtcm_base) & (sizeof dtcm - n));
    switch (a >> 24) {
    case 0x00: case 0x01: return itcm + (a & (sizeof itcm - n));
    case 0x02: return main_ram + (a & (sizeof main_ram - n));
    case 0x03: return wram + (a & (sizeof wram - n));
    case 0x04:
        if ((a & 0xFFFFFF) + n <= sizeof io) return io + (a & 0xFFFFFF);
        break;
    case 0x05: return pal + (a & (sizeof pal - n));
    case 0x06: {                              /* depende de VRAMCNT_A..I */
        uint8_t *p = vram_ptr(a & ~(n - 1));
        if (p) return p;
        memset(sink, 0, sizeof sink);         /* nenhum banco: lê zero */
        return sink;
    }
    case 0x07: return oam + (a & (sizeof oam - n));
    case 0x08: case 0x09: case 0x0A:          /* slot de GBA vazio */
        memset(sink, 0xFF, sizeof sink);
        return sink;
    }
    unmapped(a);
    memset(sink, 0, sizeof sink);
    return sink;
}

static uint32_t get(uint32_t a, unsigned n) { uint32_t v = 0; memcpy(&v, at(a, n), n); return v; }
static void put(uint32_t a, uint32_t v, unsigned n) { memcpy(at(a, n), &v, n); }

/* Divisor e raiz quadrada em hardware: o resultado fica pronto na hora. */
static void math_update(uint32_t a)
{
    if (a >= 0x04000280u && a < 0x040002A0u) {
        uint32_t mode = get(0x04000280u, 2) & 3;
        int64_t num = (int32_t)get(0x04000290u, 4), den = (int32_t)get(0x04000298u, 4), q, r;
        if (mode) num = (int64_t)(((uint64_t)get(0x04000294u, 4) << 32) | get(0x04000290u, 4));
        if (mode == 2) den = (int64_t)(((uint64_t)get(0x0400029Cu, 4) << 32) | get(0x04000298u, 4));
        if (den == 0) { q = num < 0 ? 1 : -1; r = num; }
        else if (num == INT64_MIN && den == -1) { q = num; r = 0; }
        else { q = num / den; r = num % den; }
        put(0x040002A0u, (uint32_t)q, 4); put(0x040002A4u, (uint32_t)((uint64_t)q >> 32), 4);
        put(0x040002A8u, (uint32_t)r, 4); put(0x040002ACu, (uint32_t)((uint64_t)r >> 32), 4);
    } else if (a >= 0x040002B0u && a < 0x040002C0u) {
        uint64_t v = get(0x040002B8u, 4), root = 0, bit = (uint64_t)1 << 62;
        if (get(0x040002B0u, 2) & 1) v |= (uint64_t)get(0x040002BCu, 4) << 32;
        while (bit > v) bit >>= 2;
        for (; bit; bit >>= 2) {
            if (v >= root + bit) { v -= root + bit; root = (root >> 1) + bit; }
            else root >>= 1;
        }
        put(0x040002B4u, (uint32_t)root, 4);
    }
}

/* DMA de disparo imediato. */
static void dma_start(unsigned ch)
{
    uint32_t base = 0x040000B0u + 12 * ch;
    uint32_t src = get(base, 4), dst = get(base + 4, 4), cnt = get(base + 8, 4);
    if (!(cnt >> 31) || (cnt >> 27 & 7)) return;   /* desligado ou espera um evento */
    uint32_t n = cnt & 0x1FFFFF, size = cnt >> 26 & 1 ? 4 : 2;
    int ds = cnt >> 21 & 3, ss = cnt >> 23 & 3;
    if (!n) n = 0x200000;
    for (uint32_t i = 0; i < n; i++) {
        put(dst & ~(size - 1), get(src & ~(size - 1), size), size);
        dst += ds == 1 ? -size : ds == 2 ? 0 : size;
        src += ss == 1 ? -size : ss == 2 ? 0 : size;
    }
    put(base + 8, cnt & 0x7FFFFFFF, 4);
}

static uint32_t io_read(uint32_t a, unsigned n)
{
    if (a == 0x04000006u) { vcount = (vcount + 1) % 263; return vcount; }
    if (a == 0x04000004u) return (get(a, n) & ~1u) | (vcount >= 192);
    return get(a, n);
}

static void io_write(uint32_t a, uint32_t v, unsigned n)
{
    if (a == 0x04000214u) { put(a, get(a, n) & ~v, n); return; }  /* IF: escrever 1 limpa */
    put(a, v, n);
    if (a + n > 0x04000240u && a < 0x0400024Au) vram_touch();
    math_update(a);
    if (a >= 0x040000B0u && a < 0x040000E0u && (a + n - 0x040000B0u) % 12 == 0)
        dma_start((a - 0x040000B0u) / 12);
}

uint8_t  mem_r8(uint32_t a)  { return (uint8_t)(a >> 24 == 4 ? io_read(a, 1) : get(a, 1)); }
uint16_t mem_r16(uint32_t a) { return (uint16_t)(a >> 24 == 4 ? io_read(a, 2) : get(a, 2)); }
uint32_t mem_r32(uint32_t a) { return a >> 24 == 4 ? io_read(a, 4) : get(a, 4); }
void mem_w8(uint32_t a, uint8_t v)   { if (a >> 24 == 4) io_write(a, v, 1); else put(a, v, 1); }
void mem_w16(uint32_t a, uint16_t v) { if (a >> 24 == 4) io_write(a, v, 2); else put(a, v, 2); }
void mem_w32(uint32_t a, uint32_t v) { if (a >> 24 == 4) io_write(a, v, 4); else put(a, v, 4); }

uint32_t rt_mrc(Cpu *s, uint32_t insn)
{
    (void)s;
    if ((insn >> 16 & 15) == 9 && (insn & 15) == 1) return cp15_dtcm;
    return 0;
}

void rt_mcr(Cpu *s, uint32_t insn, uint32_t value)
{
    (void)s;
    /* c9,c1,0 posiciona a DTCM; o resto (caches, proteção) não importa aqui. */
    if ((insn >> 16 & 15) == 9 && (insn & 15) == 1 && !(insn >> 5 & 7)) {
        cp15_dtcm = value;
        dtcm_base = value & 0xFFFFF000u;
    }
}

int mem_init(const char *dir)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/arm9.bin", dir);
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    size_t got = fread(main_ram, 1, sizeof main_ram, f);
    fclose(f);

    /* o que o firmware prepara antes de o jogo começar */
    snprintf(path, sizeof path, "%s/header.bin", dir);
    f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    size_t head = fread(main_ram + (0x027FFE00u & (sizeof main_ram - 1)), 1, 0x170, f);
    fclose(f);
    put(0x027FF800u, 0x00000FC2u, 4);   /* identificação do cartucho */
    put(0x027FFC00u, 0x00000FC2u, 4);
    put(0x027FFC40u, 1, 2);             /* iniciado pelo cartucho */
    put(0x04000130u, 0x03FFu, 2);       /* botões soltos (0 = apertado) */
    put(0x027FFFA8u, 0x2C00u, 2);       /* X, Y soltos; tampa aberta */
    return got > 0 && head == 0x170;
}

/* ------------------------------------------- o que o renderizador 2D lê */

const uint8_t *mem_io(void) { return io; }

volatile u8 *bw_io(u32 a) { return io + (a & (sizeof io - 1)); }
u32  bw_io_read32(u32 a) { return get(a, 4); }
void bw_io_write32(u32 a, u32 v) { put(a, v, 4); }

void *bw_ds_try_ptr(u32 a)
{
    switch (a >> 24) {
    case 0x05: return pal + (a & (sizeof pal - 1));
    case 0x06: return vram_ptr(a);
    case 0x07: return oam + (a & (sizeof oam - 1));
    default:   return NULL;
    }
}
