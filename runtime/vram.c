/*
 * Bancos de VRAM (VRAMCNT_A..I) e o que o renderizador 2D do eidos pede da
 * memória. O mapeamento (map_slot, mirror_window, map_bank e as tabelas) é
 * adaptado de sdk/dsmem.c do eidos (GPLv3); ver third_party/eidos/ORIGEM.md.
 */
#include <string.h>
#include "dsmem.h"
#include "host.h"

#define VRAM_TOTAL      0xA4000u
#define VRAM_PAGE_SHIFT 14u
#define VRAM_PAGE_SIZE  (1u << VRAM_PAGE_SHIFT)
#define VRAM_PAGES      (BW_DS_VRAM_SIZE >> VRAM_PAGE_SHIFT)
#define VRAM_LCDC_BASE  0x06800000u
#define VRAM_MAIN_BG    0x06000000u
#define VRAM_SUB_BG     0x06200000u
#define VRAM_MAIN_OBJ   0x06400000u
#define VRAM_SUB_OBJ    0x06600000u
#define VSLOT_SHIFT     13u
#define VSLOT_SIZE      (1u << VSLOT_SHIFT)
#define VSLOT_MAX       (0x80000u >> VSLOT_SHIFT)

static u8 g_vram[VRAM_TOTAL];
static u8 *g_vpage[VRAM_PAGES];
static u8 *g_vslot[BW_VSLOT_KINDS][VSLOT_MAX];
static u8 g_built[BW_VRAM_BANKS];
static int g_dirty = 1;

/* Offset into g_vram, size, and register offset of each bank. */
static const u32 k_bank_off[BW_VRAM_BANKS] = {
    0x00000, 0x20000, 0x40000, 0x60000, 0x80000,
    0x90000, 0x94000, 0x98000, 0xA0000
};
static const u32 k_bank_size[BW_VRAM_BANKS] = {
    0x20000, 0x20000, 0x20000, 0x20000, 0x10000,
    0x04000, 0x04000, 0x08000, 0x04000
};
/* VRAMCNT_A..G are 0x04000240..246; 0x04000247 is WRAMCNT; H and I follow. */
static const u32 k_bank_reg[BW_VRAM_BANKS] = {
    0x240, 0x241, 0x242, 0x243, 0x244, 0x245, 0x246, 0x248, 0x249
};

static const u32 k_slot_size[BW_VSLOT_KINDS] = {
    0x80000, 0x18000, 0x8000, 0x2000, 0x8000, 0x2000, 0x40000
};

static void map_cpu(u32 ds, u8 *mem, u32 size)
{
    for (u32 off = 0; off < size; off += VRAM_PAGE_SIZE) {
        u32 page = (ds - BW_DS_VRAM_BASE + off) >> VRAM_PAGE_SHIFT;
        if (page < VRAM_PAGES && g_vpage[page] == NULL) g_vpage[page] = mem + off;
    }
}

static void map_slot(int kind, u32 at, u8 *mem, u32 size)
{
    u32 off;

    for (off = 0; off < size; off += VSLOT_SIZE) {
        u32 piece = (at + off) >> VSLOT_SHIFT;
        if (at + off < k_slot_size[kind] && g_vslot[kind][piece] == NULL) {
            g_vslot[kind][piece] = mem + off;
        }
    }
}

/* Repeat the first `period` bytes of a 2 MiB engine window over all of it. */
static void mirror_window(u32 base, u32 period)
{
    u32 first = (base - BW_DS_VRAM_BASE) >> VRAM_PAGE_SHIFT;
    u32 per = period >> VRAM_PAGE_SHIFT;
    u32 pages = 0x200000u >> VRAM_PAGE_SHIFT;
    u32 p;

    for (p = per; p < pages; p++) {
        u8 *src = g_vpage[first + (p % per)];
        if (g_vpage[first + p] == NULL && src != NULL) {
            g_vpage[first + p] = src;
        }
    }
}

static void map_bank(int bank, u8 cnt)
{
    u8 *mem = g_vram + k_bank_off[bank];
    u32 size = k_bank_size[bank];
    u32 ofs = (cnt >> 3) & 3u;
    u32 mst = cnt & 7u;
    u32 fg_ofs = 0x4000u * (ofs & 1u) + 0x10000u * (ofs >> 1);

    if ((cnt & 0x80u) == 0u) {
        return;
    }
    if (bank <= BW_VRAM_B) {
        mst &= 3u;   /* A and B have a two-bit MST */
    }
    if (mst == 0u) {
        map_cpu(VRAM_LCDC_BASE + k_bank_off[bank], mem, size);
        return;
    }

    switch (bank) {
    case BW_VRAM_A:
    case BW_VRAM_B:
        if (mst == 1u) {
            map_cpu(VRAM_MAIN_BG + 0x20000u * ofs, mem, size);
        } else if (mst == 2u) {
            map_cpu(VRAM_MAIN_OBJ + 0x20000u * (ofs & 1u), mem, size);
        } else {
            map_slot(BW_VSLOT_TEX, 0x20000u * ofs, mem, size);
        }
        break;
    case BW_VRAM_C:
    case BW_VRAM_D:
        if (mst == 1u) {
            map_cpu(VRAM_MAIN_BG + 0x20000u * ofs, mem, size);
        } else if (mst == 2u) {
            map_slot(BW_VSLOT_ARM7, 0x20000u * (ofs & 1u), mem, size);
        } else if (mst == 3u) {
            map_slot(BW_VSLOT_TEX, 0x20000u * ofs, mem, size);
        } else if (mst == 4u) {
            map_cpu(bank == BW_VRAM_C ? VRAM_SUB_BG : VRAM_SUB_OBJ, mem, size);
        }
        break;
    case BW_VRAM_E:
        if (mst == 1u) {
            map_cpu(VRAM_MAIN_BG, mem, size);
        } else if (mst == 2u) {
            map_cpu(VRAM_MAIN_OBJ, mem, size);
        } else if (mst == 3u) {
            map_slot(BW_VSLOT_TEXPAL, 0, mem, size);
        } else if (mst == 4u) {
            map_slot(BW_VSLOT_BGEXT_MAIN, 0, mem, 0x8000u);
        }
        break;
    case BW_VRAM_F:
    case BW_VRAM_G:
        if (mst == 1u) {
            map_cpu(VRAM_MAIN_BG + fg_ofs, mem, size);
        } else if (mst == 2u) {
            map_cpu(VRAM_MAIN_OBJ + fg_ofs, mem, size);
        } else if (mst == 3u) {
            map_slot(BW_VSLOT_TEXPAL, 0x4000u * ((ofs & 1u) + (ofs >> 1) * 4u),
                     mem, size);
        } else if (mst == 4u) {
            map_slot(BW_VSLOT_BGEXT_MAIN, 0x4000u * (ofs & 1u), mem, size);
        } else if (mst == 5u) {
            map_slot(BW_VSLOT_OBJEXT_MAIN, 0, mem, 0x2000u);
        }
        break;
    case BW_VRAM_H:
        if (mst == 1u) {
            map_cpu(VRAM_SUB_BG, mem, size);
        } else if (mst == 2u) {
            map_slot(BW_VSLOT_BGEXT_SUB, 0, mem, size);
        }
        break;
    case BW_VRAM_I:
        if (mst == 1u) {
            map_cpu(VRAM_SUB_BG + 0x8000u, mem, size);
        } else if (mst == 2u) {
            map_cpu(VRAM_SUB_OBJ, mem, size);
        } else if (mst == 3u) {
            map_slot(BW_VSLOT_OBJEXT_SUB, 0, mem, 0x2000u);
        }
        break;
    default:
        break;
    }
}

static void vram_current(void)
{
    const u8 *io = mem_io();
    for (int b = 0; b < BW_VRAM_BANKS; b++)
        if (io[k_bank_reg[b]] != g_built[b]) g_dirty = 1;
    if (!g_dirty) return;
    g_dirty = 0;
    memset(g_vpage, 0, sizeof g_vpage);
    memset(g_vslot, 0, sizeof g_vslot);
    for (int b = 0; b < BW_VRAM_BANKS; b++) {
        g_built[b] = io[k_bank_reg[b]];
        map_bank(b, g_built[b]);
    }
    mirror_window(VRAM_MAIN_BG, 0x80000u);
    mirror_window(VRAM_SUB_BG, 0x20000u);
    mirror_window(VRAM_MAIN_OBJ, 0x40000u);
    mirror_window(VRAM_SUB_OBJ, 0x20000u);
}

void vram_touch(void) { g_dirty = 1; }

uint8_t *vram_ptr(uint32_t addr)       /* NULL se nenhum banco estiver ali */
{
    if (g_dirty) vram_current();
    u8 *page = g_vpage[(addr - BW_DS_VRAM_BASE) >> VRAM_PAGE_SHIFT & (VRAM_PAGES - 1)];
    return page ? page + (addr & (VRAM_PAGE_SIZE - 1)) : NULL;
}

u8 *bw_vram_slot(int kind, u32 offset, u32 *contig_out)
{
    if (contig_out) *contig_out = 0;
    if (kind < 0 || kind >= BW_VSLOT_KINDS || offset >= k_slot_size[kind]) return NULL;
    vram_current();
    u8 *piece = g_vslot[kind][offset >> VSLOT_SHIFT];
    if (!piece) return NULL;
    if (contig_out) *contig_out = VSLOT_SIZE - (offset & (VSLOT_SIZE - 1));
    return piece + (offset & (VSLOT_SIZE - 1));
}
