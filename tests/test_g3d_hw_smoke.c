/*
 * A hardware-path smoke test for the DS 3D engine.
 *
 * Uses only synthetic geometry. Every FIFO write goes through bw_ds_ptr(),
 * exactly as a translated DS register store does, then SWAP_BUFFERS must
 * produce a non-empty 256x192 RGBA frame.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dsmem.h"
#include "g3d.h"
#include "hw3d.h"

static u8 g_io[0x10000];
static u32 g_hook_lo, g_hook_hi;
static BwIoAccessHook g_access_hook;

volatile u8 *bw_io(u32 addr)
{
    if (addr < BW_DS_IO_BASE || addr - BW_DS_IO_BASE >= sizeof(g_io)) return NULL;
    return g_io + (addr - BW_DS_IO_BASE);
}

u16 bw_io_read16(u32 addr)
{
    return bw_rd16((const u8 *)bw_io(addr));
}

u32 bw_io_read32(u32 addr)
{
    return bw_rd32((const u8 *)bw_io(addr));
}

void bw_io_write16(u32 addr, u16 value)
{
    bw_wr16((u8 *)bw_io(addr), value);
}

void bw_io_write32(u32 addr, u32 value)
{
    bw_wr32((u8 *)bw_io(addr), value);
}

void bw_io_access_hook(u32 lo, u32 hi, BwIoAccessHook fn)
{
    g_hook_lo = lo;
    g_hook_hi = hi;
    g_access_hook = fn;
}

void bw_io_sync(void)
{
    if (g_access_hook != NULL) g_access_hook(0, 1);
}

void *bw_ds_ptr(u32 addr)
{
    if (addr < BW_DS_IO_BASE || addr - BW_DS_IO_BASE + 4u > sizeof(g_io)) return NULL;
    if (g_access_hook != NULL && addr >= g_hook_lo && addr < g_hook_hi)
        g_access_hook(addr, 0);
    return g_io + (addr - BW_DS_IO_BASE);
}

u32 bw_ds_addr_of(const void *host)
{
    uintptr_t p = (uintptr_t)host;
    uintptr_t base = (uintptr_t)g_io;
    if (p >= base && p - base < sizeof(g_io))
        return BW_DS_IO_BASE + (u32)(p - base);
    return 0;
}

u8 *bw_vram_slot(int kind, u32 offset, u32 *contig_out)
{
    (void)kind;
    (void)offset;
    if (contig_out != NULL) *contig_out = 0;
    return NULL; /* this test deliberately uses untextured geometry */
}

s32 g2d_sin_fx(u16 angle)
{
    return (s32)llround(sin((double)angle * (2.0 * 3.14159265358979323846 / 65536.0)) * FX32_ONE);
}

s32 g2d_cos_fx(u16 angle)
{
    return (s32)llround(cos((double)angle * (2.0 * 3.14159265358979323846 / 65536.0)) * FX32_ONE);
}

void g2d_par_run(unsigned n, void (*fn)(void *ctx, unsigned index), void *ctx)
{
    unsigned i;
    for (i = 0; i < n; i++) fn(ctx, i);
}

unsigned g2d_par_workers(void) { return 0; }

unsigned long long eidos_prof_begin(void) { return 0; }
void eidos_prof_end(int phase, unsigned long long t0) { (void)phase; (void)t0; }

static void write32(u32 addr, u32 value)
{
    volatile u32 *p = (volatile u32 *)bw_ds_ptr(addr);
    if (p == NULL) {
        fprintf(stderr, "invalid test address: %08x\n", addr);
        return;
    }
    *p = value;
}

typedef struct {
    u32 op;
    u32 n;
    u32 p[2];
} TestCmd;

static u32 pack_commands(u8 *out, const TestCmd *cmds, u32 count)
{
    u32 length = 0, i, k;
    for (i = 0; i < count; i += 4u) {
        u32 packed = 0;
        for (k = 0; k < 4u && i + k < count; k++)
            packed |= (cmds[i + k].op & 0xFFu) << (k * 8u);
        bw_wr32(out + length, packed);
        length += 4;
        for (k = 0; k < 4u && i + k < count; k++) {
            u32 j;
            for (j = 0; j < cmds[i + k].n; j++) {
                bw_wr32(out + length, cmds[i + k].p[j]);
                length += 4;
            }
        }
    }
    return length;
}

static u32 vertex_xy(s32 x, s32 y)
{
    return ((u32)x & 0xFFFFu) | (((u32)y & 0xFFFFu) << 16);
}

int main(void)
{
    static const u32 clear_color =
        4u | (8u << 5) | (12u << 10) | (31u << 16);
    static const u32 polygon_attr = 0x001F00C0u;
    static const TestCmd commands[] = {
        {0x10u, 1u, {0u, 0u}},                 /* projection matrix */
        {0x15u, 0u, {0u, 0u}},                 /* identity */
        {0x10u, 1u, {2u, 0u}},                 /* position + vector */
        {0x15u, 0u, {0u, 0u}},                 /* identity */
        {0x29u, 1u, {polygon_attr, 0u}},       /* opaque, both faces */
        {0x20u, 1u, {0x7FFFu, 0u}},            /* white */
        {0x40u, 1u, {0u, 0u}},                 /* begin triangles */
        {0x23u, 2u, {0u, 0u}},                 /* vertices filled below */
        {0x23u, 2u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x41u, 0u, {0u, 0u}},                 /* end vertices */
        {0x50u, 1u, {0u, 0u}}                  /* swap buffers */
    };
    TestCmd scene[sizeof(commands) / sizeof(commands[0])];
    u8 stream[256];
    u32 length, i, covered = 0;
    const u8 *frame;
    const u8 clear_rgb[3] = {32u, 65u, 98u};

    memcpy(scene, commands, sizeof(commands));
    scene[7].p[0] = vertex_xy(-FX32_ONE, -FX32_ONE);
    scene[7].p[1] = 0u;
    scene[8].p[0] = vertex_xy(FX32_ONE, -FX32_ONE);
    scene[8].p[1] = 0u;
    scene[9].p[0] = vertex_xy(0, FX32_ONE);
    scene[9].p[1] = 0u;

    memset(g_io, 0, sizeof(g_io));
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);

    length = pack_commands(stream, scene, (u32)(sizeof(scene) / sizeof(scene[0])));
    for (i = 0; i < length; i += 4u)
        write32(G3D_HW_GXFIFO, bw_rd32(stream + i));

    /* The pending SWAP_BUFFERS store is committed by the same hook path. */
    g3d_hw_flush();
    if (g3d_hw_frame_count() != 1u) {
        fprintf(stderr, "expected one 3D frame, got %u\n", g3d_hw_frame_count());
        return 1;
    }
    frame = g3d_hw_frame();
    if (frame == NULL) {
        fprintf(stderr, "3D frame buffer is NULL after SWAP_BUFFERS\n");
        return 1;
    }
    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
        const u8 *pixel = frame + i * 4u;
        if (pixel[0] != clear_rgb[0] || pixel[1] != clear_rgb[1] || pixel[2] != clear_rgb[2])
            covered++;
    }
    if (covered < 4000u) {
        fprintf(stderr, "synthetic triangle covered only %u pixels\n", covered);
        return 1;
    }

    printf("G3D hardware smoke test: PASS (%u changed pixels, %u frame)\n",
           covered, g3d_hw_frame_count());
    return 0;
}
