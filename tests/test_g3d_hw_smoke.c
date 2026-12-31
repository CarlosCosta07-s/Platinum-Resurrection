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
#include "host.h"

/* ROM functions are irrelevant to this synthetic test; memory itself is real. */
static const u8 g_empty_rom[0x170];
const uint8_t *rom_data = g_empty_rom;
uint32_t rom_size = sizeof(g_empty_rom);
int rom_unpack_arm9(uint8_t *out, uint32_t max)
{
    (void)out;
    return max >= 0x400000u;
}

/*
 * The synthetic model test passes no texture archive.  Keep the model
 * renderer's optional lookup dependency local to this test executable.
 */
const G3dTexture *g3d_texarchive_get(G3dTexArchive *archive, const char *name)
{
    (void)archive;
    (void)name;
    return NULL;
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
    /* Same memory helper emitted by the ARM-to-C recompiler. */
    mem_w32(addr, value);
}

static void write32_raw(u32 addr, u32 value)
{
    /* Exercise the SDK's translated pointer/store path as well. */
    volatile u32 *p = (volatile u32 *)bw_ds_ptr(addr);
    if (p == NULL) {
        fprintf(stderr, "invalid raw test address: %08x\n", addr);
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

static int run_textured_quad(void)
{
    static const u32 clear_color =
        4u | (8u << 5) | (12u << 10) | (31u << 16);
    static const u32 polygon_attr = 0x001F00C0u;
    static const u32 teximage_param = (3u << 16) | (3u << 26); /* repeat, 8x8, PAL16 */
    static const TestCmd commands[] = {
        {0x10u, 1u, {0u, 0u}},
        {0x15u, 0u, {0u, 0u}},
        {0x10u, 1u, {2u, 0u}},
        {0x15u, 0u, {0u, 0u}},
        {0x29u, 1u, {polygon_attr, 0u}},
        {0x2Au, 1u, {teximage_param, 0u}},
        {0x2Bu, 1u, {0u, 0u}},
        {0x20u, 1u, {0x7FFFu, 0u}},
        {0x40u, 1u, {1u, 0u}}, /* quads */
        {0x22u, 1u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {0u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x41u, 0u, {0u, 0u}},
        {0x50u, 1u, {0u, 0u}}
    };
    TestCmd scene[sizeof(commands) / sizeof(commands[0])];
    u8 stream[512];
    u32 length, i, covered = 0, unique = 0;
    u32 colors[64];
    const u8 *frame;
    const u8 clear_rgb[3] = {32u, 65u, 98u};

    {
        u8 texels[32];
        u8 palette[32];
        u8 *bank_a, *bank_e;
        for (i = 0; i < sizeof(texels); i++) texels[i] = (u8)(i * 37u + 11u);
        for (i = 0; i < 16u; i++) {
            u16 color = (u16)((i * 2u) & 31u)
                      | (u16)(((31u - i) & 31u) << 5)
                      | (u16)(((i * 5u) & 31u) << 10);
            bw_wr16(palette + i * 2u, color);
        }

        /* Map banks A and E into the CPU/LCDC window to fill them, then
         * switch A to texture slot 0 and E to texture-palette slot 0. */
        mem_w8(0x04000240u, 0x80u);
        mem_w8(0x04000244u, 0x80u);
        bank_a = vram_ptr(0x06800000u);
        bank_e = vram_ptr(0x06880000u);
        if (bank_a == NULL || bank_e == NULL) {
            fprintf(stderr, "could not map VRAM A/E through the runtime\n");
            return 1;
        }
        memcpy(bank_a, texels, sizeof(texels));
        memcpy(bank_e, palette, sizeof(palette));
        mem_w8(0x04000240u, 0x83u);
        mem_w8(0x04000244u, 0x83u);
    }

    memcpy(scene, commands, sizeof(commands));
    scene[10].p[0] = vertex_xy(-FX32_ONE, -FX32_ONE);
    scene[10].p[1] = 0u;
    scene[12].p[0] = vertex_xy(FX32_ONE, -FX32_ONE);
    scene[12].p[1] = 0u;
    scene[14].p[0] = vertex_xy(FX32_ONE, FX32_ONE);
    scene[14].p[1] = 0u;
    scene[16].p[0] = vertex_xy(-FX32_ONE, FX32_ONE);
    scene[16].p[1] = 0u;

    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);

    length = pack_commands(stream, scene, (u32)(sizeof(scene) / sizeof(scene[0])));
    for (i = 0; i < length; i += 4u)
        write32_raw(G3D_HW_GXFIFO, bw_rd32(stream + i));
    g3d_hw_flush();

    frame = g3d_hw_frame();
    if (g3d_hw_frame_count() != 1u || frame == NULL) {
        fprintf(stderr, "textured GX list did not produce a frame\n");
        return 1;
    }
    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
        const u8 *pixel = frame + i * 4u;
        u32 key, j;
        int seen = 0;
        if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] && pixel[2] == clear_rgb[2])
            continue;
        covered++;
        key = ((u32)pixel[0] << 16) | ((u32)pixel[1] << 8) | pixel[2];
        for (j = 0; j < unique; j++) if (colors[j] == key) { seen = 1; break; }
        if (!seen && unique < sizeof(colors) / sizeof(colors[0])) colors[unique++] = key;
    }
    if (covered < 4000u || unique < 4u) {
        fprintf(stderr, "textured quad: %u covered pixels, %u unique colours\n", covered, unique);
        return 1;
    }
    printf("G3D texture smoke test: PASS (%u pixels, %u colours)\n", covered, unique);

    /* Repeat the exact same textured command list, this time using the
     * production ARM9 DMA implementation to stream words into GXFIFO. */
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);
    for (i = 0; i < length; i += 4u)
        mem_w32(0x02000000u + i, bw_rd32(stream + i));
    mem_w32(0x040000B0u, 0x02000000u);       /* DMA0 source */
    mem_w32(0x040000B4u, G3D_HW_GXFIFO);     /* fixed GXFIFO destination */
    mem_w32(0x040000B8u, 0x84000000u | (2u << 21) | (length / 4u));
    g3d_hw_flush();

    frame = g3d_hw_frame();
    covered = 0;
    unique = 0;
    memset(colors, 0, sizeof(colors));
    if (frame == NULL || g3d_hw_frame_count() != 1u) {
        fprintf(stderr, "DMA GX transfer did not produce a frame\n");
        return 1;
    }
    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
        const u8 *pixel = frame + i * 4u;
        u32 key, j;
        int seen = 0;
        if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] && pixel[2] == clear_rgb[2])
            continue;
        covered++;
        key = ((u32)pixel[0] << 16) | ((u32)pixel[1] << 8) | pixel[2];
        for (j = 0; j < unique; j++) if (colors[j] == key) { seen = 1; break; }
        if (!seen && unique < sizeof(colors) / sizeof(colors[0])) colors[unique++] = key;
    }
    if (covered < 4000u || unique < 4u) {
        fprintf(stderr, "DMA textured quad: %u covered pixels, %u unique colours\n", covered, unique);
        return 1;
    }
    printf("G3D DMA texture smoke test: PASS (%u pixels, %u colours)\n", covered, unique);

    /*
     * Protect the existing optional 2x mode without changing the renderer:
     * replay the same DMA-fed scene and verify the published frame really
     * has a 2x target and the expected fourfold pixel coverage.
     */
    g3d_hw_set_scale(2u);
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);
    for (i = 0; i < length; i += 4u)
        mem_w32(0x02000000u + i, bw_rd32(stream + i));
    mem_w32(0x040000B0u, 0x02000000u);
    mem_w32(0x040000B4u, G3D_HW_GXFIFO);
    mem_w32(0x040000B8u, 0x84000000u | (2u << 21) | (length / 4u));
    g3d_hw_flush();

    frame = g3d_hw_frame();
    if (frame == NULL || g3d_hw_frame_count() != 1u ||
        g3d_hw_frame_scale() != 2u) {
        fprintf(stderr, "2x textured GX list did not publish a 2x frame\n");
        g3d_hw_set_scale(1u);
        return 1;
    }

    covered = 0;
    unique = 0;
    memset(colors, 0, sizeof(colors));
    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H * 4u; i++) {
        const u8 *pixel = frame + i * 4u;
        u32 key, j;
        int seen = 0;
        if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] &&
            pixel[2] == clear_rgb[2]) {
            continue;
        }
        covered++;
        key = ((u32)pixel[0] << 16) | ((u32)pixel[1] << 8) | pixel[2];
        for (j = 0; j < unique; j++) {
            if (colors[j] == key) {
                seen = 1;
                break;
            }
        }
        if (!seen && unique < sizeof(colors) / sizeof(colors[0])) {
            colors[unique++] = key;
        }
    }
    g3d_hw_set_scale(1u);
    if (covered < 16000u || unique < 4u) {
        fprintf(stderr, "2x textured quad: %u covered pixels, %u unique colours\n",
                covered, unique);
        return 1;
    }
    printf("G3D 2x texture smoke test: PASS (%u pixels, %u colours)\n",
           covered, unique);

    /* The quality toggle must also restore the native target after 2x. */
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);
    for (i = 0; i < length; i += 4u)
        mem_w32(0x02000000u + i, bw_rd32(stream + i));
    mem_w32(0x040000B0u, 0x02000000u);
    mem_w32(0x040000B4u, G3D_HW_GXFIFO);
    mem_w32(0x040000B8u, 0x84000000u | (2u << 21) | (length / 4u));
    g3d_hw_flush();

    frame = g3d_hw_frame();
    if (frame == NULL || g3d_hw_frame_count() != 1u ||
        g3d_hw_frame_scale() != 1u) {
        fprintf(stderr, "returning from 2x did not restore a native frame\n");
        return 1;
    }

    covered = 0;
    unique = 0;
    memset(colors, 0, sizeof(colors));
    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
        const u8 *pixel = frame + i * 4u;
        u32 key, j;
        int seen = 0;
        if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] &&
            pixel[2] == clear_rgb[2]) {
            continue;
        }
        covered++;
        key = ((u32)pixel[0] << 16) | ((u32)pixel[1] << 8) | pixel[2];
        for (j = 0; j < unique; j++) {
            if (colors[j] == key) {
                seen = 1;
                break;
            }
        }
        if (!seen && unique < sizeof(colors) / sizeof(colors[0])) {
            colors[unique++] = key;
        }
    }
    if (covered < 4000u || unique < 4u) {
        fprintf(stderr, "restored 1x textured quad: %u pixels, %u colours\n",
                covered, unique);
        return 1;
    }
    printf("G3D 1x restore test: PASS (%u pixels, %u colours)\n",
           covered, unique);
    return 0;
}


static int test_viewport_clipping(void)
{
    static const u32 clear_color =
        4u | (8u << 5) | (12u << 10) | (31u << 16);
    static const u32 polygon_attr = 0x001F00C0u;
    static const TestCmd commands[] = {
        {0x10u, 1u, {0u, 0u}},
        {0x15u, 0u, {0u, 0u}},
        {0x10u, 1u, {2u, 0u}},
        {0x15u, 0u, {0u, 0u}},
        {0x29u, 1u, {polygon_attr, 0u}},
        {0x20u, 1u, {0x7FFFu, 0u}},
        {0x60u, 1u, {(143u << 24) | (191u << 16) | (48u << 8) | 64u, 0u}},
        {0x40u, 1u, {1u, 0u}}, /* quads */
        {0x23u, 2u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x41u, 0u, {0u, 0u}},
        {0x50u, 1u, {0u, 0u}}
    };
    TestCmd scene[sizeof(commands) / sizeof(commands[0])];
    u8 stream[256];
    u32 length, i, x, y, inside = 0, outside = 0;
    const u8 *frame;
    const u8 clear_rgb[3] = {32u, 65u, 98u};

    memcpy(scene, commands, sizeof(commands));
    scene[8].p[0] = vertex_xy(-FX32_ONE * 3 / 2, -FX32_ONE * 3 / 2);
    scene[8].p[1] = 0u;
    scene[9].p[0] = vertex_xy(FX32_ONE * 3 / 2, -FX32_ONE * 3 / 2);
    scene[9].p[1] = 0u;
    scene[10].p[0] = vertex_xy(FX32_ONE * 3 / 2, FX32_ONE * 3 / 2);
    scene[10].p[1] = 0u;
    scene[11].p[0] = vertex_xy(-FX32_ONE * 3 / 2, FX32_ONE * 3 / 2);
    scene[11].p[1] = 0u;

    g3d_hw_set_scale(1u);
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);

    length = pack_commands(stream, scene,
                           (u32)(sizeof(scene) / sizeof(scene[0])));
    for (i = 0; i < length; i += 4u)
        write32_raw(G3D_HW_GXFIFO, bw_rd32(stream + i));
    g3d_hw_flush();

    frame = g3d_hw_frame();
    if (frame == NULL || g3d_hw_frame_count() != 1u) {
        fprintf(stderr, "viewport GX list did not produce a frame\n");
        return 1;
    }

    for (y = 0; y < G3D_SCREEN_H; y++) {
        for (x = 0; x < G3D_SCREEN_W; x++) {
            const u8 *pixel = frame + (y * G3D_SCREEN_W + x) * 4u;
            if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] &&
                pixel[2] == clear_rgb[2]) {
                continue;
            }
            if (x >= 64u && x <= 191u && y >= 48u && y <= 143u) {
                inside++;
            } else {
                outside++;
            }
        }
    }

    if (inside < 1000u || outside != 0u) {
        fprintf(stderr,
                "viewport clip: %u pixels inside, %u outside viewport\n",
                inside, outside);
        return 1;
    }

    puts("G3D viewport clipping test: PASS");
    return 0;
}

static int test_viewport_state_per_polygon(void)
{
    static const u32 clear_color =
        4u | (8u << 5) | (12u << 10) | (31u << 16);
    static const u32 polygon_attr = 0x001F00C0u;
    static const u32 left_viewport =
        (191u << 24) | (127u << 16);
    static const u32 right_viewport =
        (191u << 24) | (255u << 16) | 128u;
    static const TestCmd commands[] = {
        {0x10u, 1u, {0u, 0u}}, /* projection */
        {0x15u, 0u, {0u, 0u}},
        {0x10u, 1u, {2u, 0u}}, /* position + vector */
        {0x15u, 0u, {0u, 0u}},
        {0x29u, 1u, {polygon_attr, 0u}},
        {0x20u, 1u, {0x7FFFu, 0u}},
        {0x60u, 1u, {left_viewport, 0u}},
        {0x40u, 1u, {1u, 0u}}, /* left quad */
        {0x22u, 1u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {0u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x41u, 0u, {0u, 0u}},
        {0x60u, 1u, {right_viewport, 0u}},
        {0x40u, 1u, {1u, 0u}}, /* right quad */
        {0x22u, 1u, {0u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 0u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {256u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x22u, 1u, {0u, 256u}},
        {0x23u, 2u, {0u, 0u}},
        {0x41u, 0u, {0u, 0u}},
        {0x50u, 1u, {0u, 0u}}
    };
    TestCmd scene[sizeof(commands) / sizeof(commands[0])];
    u8 stream[512];
    u32 length, i, left_pixels = 0, right_pixels = 0;
    const u8 *frame;
    const u8 clear_rgb[3] = {32u, 65u, 98u};

    memcpy(scene, commands, sizeof(commands));
    scene[9].p[0] = vertex_xy(-FX32_ONE, -FX32_ONE);
    scene[9].p[1] = 0u;
    scene[11].p[0] = vertex_xy(FX32_ONE, -FX32_ONE);
    scene[11].p[1] = 0u;
    scene[13].p[0] = vertex_xy(FX32_ONE, FX32_ONE);
    scene[13].p[1] = 0u;
    scene[15].p[0] = vertex_xy(-FX32_ONE, FX32_ONE);
    scene[15].p[1] = 0u;
    scene[20].p[0] = vertex_xy(-FX32_ONE, -FX32_ONE);
    scene[20].p[1] = 0u;
    scene[22].p[0] = vertex_xy(FX32_ONE, -FX32_ONE);
    scene[22].p[1] = 0u;
    scene[24].p[0] = vertex_xy(FX32_ONE, FX32_ONE);
    scene[24].p[1] = 0u;
    scene[26].p[0] = vertex_xy(-FX32_ONE, FX32_ONE);
    scene[26].p[1] = 0u;

    g3d_hw_set_scale(1u);
    g3d_hw_reset();
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR, clear_color);
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);

    length = pack_commands(stream, scene,
                           (u32)(sizeof(scene) / sizeof(scene[0])));
    for (i = 0; i < length; i += 4u) {
        write32_raw(G3D_HW_GXFIFO, bw_rd32(stream + i));
    }
    g3d_hw_flush();

    frame = g3d_hw_frame();
    if (frame == NULL || g3d_hw_frame_count() != 1u) {
        fprintf(stderr, "two-viewport GX list did not produce a frame\n");
        return 1;
    }

    for (i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
        const u8 *pixel = frame + i * 4u;
        u32 x = i % G3D_SCREEN_W;
        if (pixel[0] == clear_rgb[0] && pixel[1] == clear_rgb[1] &&
            pixel[2] == clear_rgb[2]) {
            continue;
        }
        if (x < 128u) {
            left_pixels++;
        } else {
            right_pixels++;
        }
    }

    if (left_pixels < 10000u || right_pixels < 10000u) {
        fprintf(stderr,
                "per-polygon viewport: left %u pixels, right %u pixels\n",
                left_pixels, right_pixels);
        return 1;
    }

    puts("G3D per-polygon viewport state test: PASS");
    return 0;
}

static int snapshot_quad_added;
static int snapshot_quad_viewport_ok;

static void test_snapshot_backdrop(G3dBackdrop *out)
{
    static const s32 clip[4][4] = {
        { -FX32_ONE,  FX32_ONE, 0, FX32_ONE },
        {  FX32_ONE,  FX32_ONE, 0, FX32_ONE },
        {  FX32_ONE, -FX32_ONE, 0, FX32_ONE },
        { -FX32_ONE, -FX32_ONE, 0, FX32_ONE }
    };
    static const u8 rgba[4] = { 255u, 255u, 255u, 255u };

    (void)out;
    snapshot_quad_added =
        g3d_hw_snapshot_add_quad(clip, rgba, 1u, 1u) == 0;
}

static void test_snapshot_capture(const G3dSnapshot *snapshot)
{
    const G3dPoly *poly;

    if (!snapshot_quad_added || snapshot == NULL || snapshot->n_polys == 0u) {
        return;
    }
    poly = &snapshot->polys[snapshot->n_polys - 1u];
    snapshot_quad_viewport_ok =
        poly->count == 4u && poly->viewport == G3D_VIEWPORT_FULL;
}

static int test_snapshot_quad_viewport(void)
{
    static const TestCmd commands[] = {
        {0x50u, 1u, {0u, 0u}}
    };
    u8 stream[16];
    u32 length, i;

    snapshot_quad_added = 0;
    snapshot_quad_viewport_ok = 0;

    g3d_hw_reset();
    g3d_hw_snapshot_enable(1);
    g3d_hw_set_backdrop_hook(test_snapshot_backdrop);
    g3d_hw_set_snapshot_hook(test_snapshot_capture);
    bw_io_write16(G3D_HW_DISP3DCNT, 0x0009u);
    bw_io_write32(G3D_HW_CLEAR_COLOR,
                  4u | (8u << 5) | (12u << 10) | (31u << 16));
    bw_io_write16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);

    length = pack_commands(stream, commands,
                           (u32)(sizeof(commands) / sizeof(commands[0])));
    for (i = 0; i < length; i += 4u) {
        write32_raw(G3D_HW_GXFIFO, bw_rd32(stream + i));
    }
    g3d_hw_flush();

    g3d_hw_set_backdrop_hook(NULL);
    g3d_hw_set_snapshot_hook(NULL);
    g3d_hw_snapshot_enable(0);

    if (g3d_hw_frame_count() != 1u || !snapshot_quad_added ||
        !snapshot_quad_viewport_ok) {
        fprintf(stderr,
                "snapshot quad viewport: frames %u, added %d, full viewport %d\n",
                g3d_hw_frame_count(), snapshot_quad_added,
                snapshot_quad_viewport_ok);
        return 1;
    }

    puts("G3D snapshot quad viewport test: PASS");
    return 0;
}

static u32 count_drawn_pixels(const G3dTarget *target)
{
    u32 count = 0;
    u32 i, total = target->width * target->height;

    for (i = 0; i < total; i++) {
        if (target->rgba[i * 4u + 3u] != 0) {
            count++;
        }
    }
    return count;
}

static void make_depth_triangle(G3dVertex tri[3], fx32 z,
                                 u8 r, u8 g, u8 b)
{
    tri[0].x = -FX32_ONE;
    tri[0].y = -FX32_ONE;
    tri[1].x = FX32_ONE;
    tri[1].y = -FX32_ONE;
    tri[2].x = 0;
    tri[2].y = FX32_ONE;

    for (u32 i = 0; i < 3u; i++) {
        tri[i].z = z;
        tri[i].w = FX32_ONE;
        tri[i].r = r;
        tri[i].g = g;
        tri[i].b = b;
    }
}

static int test_depth_ordering(void)
{
    G3dTarget target;
    G3dVertex far_tri[3] = { 0 };
    G3dVertex near_tri[3] = { 0 };
    G3dVertex equal_tri[3] = { 0 };
    G3dVertex outside_tolerance[3] = { 0 };
    const u32 attr = 0x001F00C0u; /* opaque, draw both faces */
    const u32 equal_attr = attr | (1u << 14);
    const u32 center = (G3D_SCREEN_H / 2u * G3D_SCREEN_W + G3D_SCREEN_W / 2u) * 4u;
    int result = 1;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "depth test: could not allocate render target\n");
        return 1;
    }

    make_depth_triangle(far_tri, (FX32_ONE * 3) / 4, 255u, 0u, 0u);
    make_depth_triangle(near_tri, FX32_ONE / 4, 0u, 0u, 255u);
    make_depth_triangle(equal_tri, FX32_ONE / 4, 0u, 255u, 0u);

    /* A nearer opaque polygon must win regardless of submission order. */
    g3d_target_clear(&target, 0u, 0u, 0u, 255u);
    g3d_raster_polygon(&target, far_tri, 3u, attr, 0u, NULL);
    g3d_raster_polygon(&target, near_tri, 3u, attr, 0u, NULL);
    if (target.rgba[center] != 0u || target.rgba[center + 1u] != 0u ||
        target.rgba[center + 2u] != 255u) {
        fprintf(stderr, "depth test: nearer polygon lost when drawn second\n");
        goto done;
    }

    g3d_target_clear(&target, 0u, 0u, 0u, 255u);
    g3d_raster_polygon(&target, near_tri, 3u, attr, 0u, NULL);
    g3d_raster_polygon(&target, far_tri, 3u, attr, 0u, NULL);
    if (target.rgba[center] != 0u || target.rgba[center + 1u] != 0u ||
        target.rgba[center + 2u] != 255u) {
        fprintf(stderr, "depth test: farther polygon overwrote nearer polygon\n");
        goto done;
    }

    /* Equal depth is strict by default: the first polygon remains visible. */
    g3d_target_clear(&target, 0u, 0u, 0u, 255u);
    g3d_raster_polygon(&target, near_tri, 3u, attr, 0u, NULL);
    g3d_raster_polygon(&target, equal_tri, 3u, attr, 0u, NULL);
    if (target.rgba[center] != 0u || target.rgba[center + 1u] != 0u ||
        target.rgba[center + 2u] != 255u) {
        fprintf(stderr, "depth test: coincident polygon overwrote the first one\n");
        goto done;
    }

    /* DEPTH_EQ permits a coincident decal to be drawn on the surface. */
    g3d_target_clear(&target, 0u, 0u, 0u, 255u);
    g3d_raster_polygon(&target, near_tri, 3u, attr, 0u, NULL);
    g3d_raster_polygon(&target, equal_tri, 3u, equal_attr, 0u, NULL);
    if (target.rgba[center] != 0u || target.rgba[center + 1u] != 255u ||
        target.rgba[center + 2u] != 0u) {
        fprintf(stderr, "depth-equal test: coincident decal was rejected\n");
        goto done;
    }

    /* One fixed-point unit is outside the documented 23-bit tolerance. */
    make_depth_triangle(outside_tolerance, FX32_ONE / 4 + 1, 255u, 0u, 0u);
    g3d_target_clear(&target, 0u, 0u, 0u, 255u);
    g3d_raster_polygon(&target, near_tri, 3u, attr, 0u, NULL);
    g3d_raster_polygon(&target, outside_tolerance, 3u, equal_attr, 0u, NULL);
    if (target.rgba[center] != 0u || target.rgba[center + 1u] != 0u ||
        target.rgba[center + 2u] != 255u) {
        fprintf(stderr, "depth-equal test: polygon outside tolerance was accepted\n");
        goto done;
    }

    puts("G3D opaque depth ordering test: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}

static int expect_center_rgba(const G3dTarget *target, const char *label,
                                u8 red, u8 green, u8 blue, u8 alpha)
{
    const u32 center =
        (G3D_SCREEN_H / 2u * G3D_SCREEN_W + G3D_SCREEN_W / 2u) * 4u;
    const u8 *pixel = target->rgba + center;

    if (pixel[0] != red || pixel[1] != green ||
        pixel[2] != blue || pixel[3] != alpha) {
        fprintf(stderr,
                "%s: expected RGBA %u,%u,%u,%u; got %u,%u,%u,%u\n",
                label, red, green, blue, alpha,
                pixel[0], pixel[1], pixel[2], pixel[3]);
        return 0;
    }
    return 1;
}

static int test_alpha_blending(void)
{
    G3dTarget target;
    G3dVertex red_tri[3] = { 0 };
    G3dVertex green_tri[3] = { 0 };
    const u32 alpha16 = (16u << 16) | 0xC0u;
    const u32 alpha17 = (17u << 16) | 0xC0u;
    int result = 1;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "alpha test: could not allocate render target\n");
        return 1;
    }

    make_depth_triangle(red_tri, FX32_ONE / 4, 255u, 0u, 0u);
    make_depth_triangle(green_tri, FX32_ONE / 4, 0u, 255u, 0u);

    /* A 5-bit alpha of 16 blends red over an opaque blue backdrop. */
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    if (!expect_center_rgba(&target, "translucent blend", 131u, 0u, 123u, 255u))
        goto done;

    /* Overlapping faces with the same polygon ID must only blend once. */
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    g3d_raster_polygon(&target, green_tri, 3u, alpha16, 0u, NULL);
    if (!expect_center_rgba(&target, "same polygon ID", 131u, 0u, 123u, 255u))
        goto done;

    /* A different polygon ID may blend over the first translucent polygon. */
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    g3d_raster_polygon(&target, green_tri, 3u, alpha16 | (1u << 24), 0u, NULL);
    if (!expect_center_rgba(&target, "different polygon ID", 63u, 131u, 59u, 255u))
        goto done;

    /* With blending disabled, the source colour replaces the old colour. */
    target.no_blend = 1u;
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    if (!expect_center_rgba(&target, "blend disabled", 255u, 0u, 0u, 255u))
        goto done;
    target.no_blend = 0u;

    /* A translucent pixel over a clear-alpha-zero pixel keeps its own alpha. */
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    if (!expect_center_rgba(&target, "transparent backdrop", 255u, 0u, 0u, 131u))
        goto done;

    /* Alpha-test reference is exclusive: alpha 16 is rejected at ref 16. */
    target.alpha_ref = 16u;
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    if (!expect_center_rgba(&target, "alpha test threshold", 0u, 0u, 255u, 255u))
        goto done;
    g3d_raster_polygon(&target, red_tri, 3u, alpha17, 0u, NULL);
    if (!expect_center_rgba(&target, "alpha above threshold", 139u, 0u, 115u, 255u))
        goto done;

    /* Translucent depth writes are opt-in; opaque geometry behind must remain visible otherwise. */
    target.alpha_ref = 0u;
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16, 0u, NULL);
    g3d_raster_polygon(&target, green_tri, 3u, 0x001F00C0u, 0u, NULL);
    if (!expect_center_rgba(&target, "translucent depth write disabled", 0u, 255u, 0u, 255u))
        goto done;

    /* With XLU_DEPTH set, the translucent surface occludes an equal-depth surface. */
    g3d_target_clear(&target, 0u, 0u, 255u, 255u);
    g3d_raster_polygon(&target, red_tri, 3u, alpha16 | (1u << 11), 0u, NULL);
    g3d_raster_polygon(&target, green_tri, 3u, 0x001F00C0u, 0u, NULL);
    if (!expect_center_rgba(&target, "translucent depth write enabled", 131u, 0u, 123u, 255u))
        goto done;

    puts("G3D alpha blending and test rules: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}

static void set_sort_vertex(G3dVertex *vertex, fx32 x, fx32 y)
{
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x;
    vertex->y = y;
    vertex->w = FX32_ONE;
}

static int test_translucent_sorting(void)
{
    G3dVertex vertices[12];
    u32 indices[12] = { 0u, 1u, 2u, 3u, 4u, 5u,
                        6u, 7u, 8u, 9u, 10u, 11u };
    const G3dPoly original[6] = {
        { .count = 0u, .attr = 0x001F00C0u, .tag = 0xA0u, .viewport = 0xBFFF0000u },
        { .first = 0u, .count = 3u, .attr = 0x001000C0u, .tag = 0xA1u, .viewport = 0xBF7F0000u },
        { .count = 0u, .attr = 0x001F00C0u, .tag = 0xA2u, .viewport = 0xBFFF0080u },
        { .first = 3u, .count = 3u, .attr = 0x001000C0u, .tag = 0xA3u, .viewport = 0x5F7F0000u },
        { .first = 6u, .count = 3u, .attr = 0x001000C0u, .tag = 0xA4u, .viewport = 0x5FBF0080u },
        { .first = 9u, .count = 3u, .attr = 0x001000C0u, .tag = 0xA5u, .viewport = 0xBFFF6000u }
    };
    const u32 automatic_order[6] = {
        0xA0u, 0xA2u, 0xA3u, 0xA4u, 0xA5u, 0xA1u
    };
    const u32 manual_order[6] = {
        0xA0u, 0xA2u, 0xA1u, 0xA3u, 0xA4u, 0xA5u
    };
    const u32 automatic_viewports[6] = {
        0xBFFF0000u, 0xBFFF0080u, 0x5F7F0000u,
        0x5FBF0080u, 0xBFFF6000u, 0xBF7F0000u
    };
    const u32 manual_viewports[6] = {
        0xBFFF0000u, 0xBFFF0080u, 0xBF7F0000u,
        0x5F7F0000u, 0x5FBF0080u, 0xBFFF6000u
    };
    G3dPoly polygons[6];
    G3dGeom geom = {
        .verts = vertices, .n_verts = 12u, .cap_verts = 12u,
        .idx = indices, .n_idx = 12u, .cap_idx = 12u,
        .polys = polygons, .n_polys = 6u, .cap_polys = 6u
    };

    /* A: topmost y=0.5, then x=-0.5. */
    set_sort_vertex(&vertices[0], -FX32_ONE / 2, FX32_ONE / 2);
    set_sort_vertex(&vertices[1], FX32_ONE / 2, FX32_ONE / 2);
    set_sort_vertex(&vertices[2], 0, -FX32_ONE / 2);

    /* B: smaller screen y (0.75 in clip space), therefore first. */
    set_sort_vertex(&vertices[3], 0, FX32_ONE * 3 / 4);
    set_sort_vertex(&vertices[4], -FX32_ONE / 4, FX32_ONE / 4);
    set_sort_vertex(&vertices[5], FX32_ONE / 4, FX32_ONE / 4);

    /* C and D tie on y and x; their original order must remain stable. */
    set_sort_vertex(&vertices[6], -FX32_ONE * 3 / 4, FX32_ONE / 2);
    set_sort_vertex(&vertices[7], -FX32_ONE / 4, FX32_ONE / 2);
    set_sort_vertex(&vertices[8], -FX32_ONE / 2, -FX32_ONE / 2);
    set_sort_vertex(&vertices[9], -FX32_ONE * 3 / 4, FX32_ONE / 2);
    set_sort_vertex(&vertices[10], -FX32_ONE / 4, FX32_ONE / 2);
    set_sort_vertex(&vertices[11], -FX32_ONE / 2, -FX32_ONE / 2);

    memcpy(polygons, original, sizeof(original));
    g3d_geom_sort(&geom, 0);
    for (u32 i = 0; i < 6u; i++) {
        if (polygons[i].tag != automatic_order[i] ||
            polygons[i].viewport != automatic_viewports[i]) {
            fprintf(stderr,
                    "automatic translucent sort: index %u tag %#x/%#x viewport %#x/%#x\n",
                    i, automatic_order[i], polygons[i].tag,
                    automatic_viewports[i], polygons[i].viewport);
            return 1;
        }
    }

    memcpy(polygons, original, sizeof(original));
    g3d_geom_sort(&geom, 1);
    for (u32 i = 0; i < 6u; i++) {
        if (polygons[i].tag != manual_order[i] ||
            polygons[i].viewport != manual_viewports[i]) {
            fprintf(stderr,
                    "manual translucent sort: index %u tag %#x/%#x viewport %#x/%#x\n",
                    i, manual_order[i], polygons[i].tag,
                    manual_viewports[i], polygons[i].viewport);
            return 1;
        }
    }

    puts("G3D translucent polygon sorting test: PASS");
    return 0;
}

static int test_raster_division_estimate(void)
{
    G3dTarget target;
    G3dVertex perspective[3] = { 0 };
    const u32 attr = 0x001F00C0u;
    int result = 1;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "raster division test: could not allocate render target\n");
        return 1;
    }

    /* Keep the same projected triangle while varying clip-space w. */
    perspective[0].x = -FX32_ONE / 2;
    perspective[0].y = -FX32_ONE / 2;
    perspective[0].z = FX32_ONE / 4;
    perspective[0].w = FX32_ONE;
    perspective[0].s = 0;
    perspective[0].t = 0;
    perspective[0].r = 255u;

    perspective[1].x = FX32_ONE;
    perspective[1].y = -FX32_ONE;
    perspective[1].z = FX32_ONE / 2;
    perspective[1].w = FX32_ONE * 2;
    perspective[1].s = 128;
    perspective[1].t = 0;
    perspective[1].g = 255u;

    perspective[2].x = 0;
    perspective[2].y = FX32_ONE * 3 / 4;
    perspective[2].z = FX32_ONE * 3 / 8;
    perspective[2].w = FX32_ONE * 3 / 2;
    perspective[2].s = 64;
    perspective[2].t = 128;
    perspective[2].b = 255u;

    g3d_raster_selfcheck = 1;
    g3d_raster_div_double = 1;
    for (u32 mode = 0; mode < 2u; mode++) {
        u32 changed = 0;

        target.wbuffer = mode;
        g3d_target_clear(&target, 0u, 0u, 0u, 255u);
        g3d_raster_mismatches = 0;
        g3d_raster_polygon(&target, perspective, 3u, attr, 0u, NULL);

        for (u32 i = 0; i < G3D_SCREEN_W * G3D_SCREEN_H; i++) {
            const u8 *pixel = target.rgba + i * 4u;
            if (pixel[0] != 0u || pixel[1] != 0u || pixel[2] != 0u) {
                changed++;
            }
        }

        if (changed < 100u || g3d_raster_mismatches != 0u) {
            fprintf(stderr,
                    "raster division estimate mode %u: %u pixels, %lu mismatches\n",
                    mode, changed, g3d_raster_mismatches);
            goto done;
        }
    }

    puts("G3D perspective division estimate tests: PASS");
    result = 0;

done:
    g3d_raster_selfcheck = 0;
    g3d_raster_div_double = 0;
    g3d_target_free(&target);
    return result;
}

static int test_polygon_culling(void)
{
    G3dTarget target;
    G3dVertex front[3] = { 0 };
    G3dVertex back[3] = { 0 };
    const u32 front_only = 0x001F0080u;
    const u32 back_only = 0x001F0040u;
    int result = 1;

    make_depth_triangle(front, FX32_ONE / 4, 255u, 255u, 255u);
    back[0] = front[0];
    back[1] = front[2];
    back[2] = front[1];

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "polygon culling test: could not allocate render target\n");
        return 1;
    }

    /* The standard triangle winding is a front face in the GX screen space. */
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, front, 3u, front_only, 0u, NULL);
    if (count_drawn_pixels(&target) == 0u) {
        fprintf(stderr, "polygon culling test: front face was rejected\n");
        goto done;
    }

    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, front, 3u, back_only, 0u, NULL);
    if (count_drawn_pixels(&target) != 0u) {
        fprintf(stderr, "polygon culling test: front face passed back-only mode\n");
        goto done;
    }

    /* Reversing the winding turns the same geometry into a back face. */
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, back, 3u, back_only, 0u, NULL);
    if (count_drawn_pixels(&target) == 0u) {
        fprintf(stderr, "polygon culling test: back face was rejected\n");
        goto done;
    }

    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, back, 3u, front_only, 0u, NULL);
    if (count_drawn_pixels(&target) != 0u) {
        fprintf(stderr, "polygon culling test: back face passed front-only mode\n");
        goto done;
    }

    /* The port's missing-attribute fallback must stay double-sided and opaque. */
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, front, 3u, 0u, 0u, NULL);
    if (count_drawn_pixels(&target) == 0u) {
        fprintf(stderr, "polygon culling test: default attributes rejected front face\n");
        goto done;
    }

    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, back, 3u, 0u, 0u, NULL);
    if (count_drawn_pixels(&target) == 0u) {
        fprintf(stderr, "polygon culling test: default attributes rejected back face\n");
        goto done;
    }

    puts("G3D polygon culling test: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}

static void set_clip_axis(G3dVertex *vertex, int axis, fx32 value)
{
    if (axis == 0) {
        vertex->x = value;
    } else {
        vertex->y = value;
    }
}

static int test_one_frustum_side(G3dTarget *target, const char *label,
                                 int axis, int side, u32 outside_vertex)
{
    G3dVertex tri[3] = { 0 };
    const fx32 outside = side < 0 ? -2 * FX32_ONE : 2 * FX32_ONE;
    u32 full, clipped;

    make_depth_triangle(tri, FX32_ONE / 4, 255u, 255u, 255u);
    g3d_target_clear(target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(target, tri, 3u, 0x001F00C0u, 0u, NULL);
    full = count_drawn_pixels(target);
    if (full == 0u) {
        fprintf(stderr, "%s clipping test: baseline triangle was invisible\n", label);
        return 1;
    }

    for (u32 i = 0; i < 3u; i++)
        set_clip_axis(&tri[i], axis, outside);
    g3d_target_clear(target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(target, tri, 3u, 0x001F00C0u, 0u, NULL);
    if (count_drawn_pixels(target) != 0u) {
        fprintf(stderr, "%s clipping test: fully outside triangle was drawn\n", label);
        return 1;
    }

    make_depth_triangle(tri, FX32_ONE / 4, 255u, 255u, 255u);
    set_clip_axis(&tri[outside_vertex], axis, outside);
    g3d_target_clear(target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(target, tri, 3u, 0x001F00C0u, 0u, NULL);
    clipped = count_drawn_pixels(target);
    if (clipped == 0u || clipped == full) {
        fprintf(stderr, "%s clipping test: clipped coverage %u, full coverage %u\n",
                label, clipped, full);
        return 1;
    }
    return 0;
}

static int test_side_frustum_clipping(void)
{
    G3dTarget target;
    int result = 1;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "side clipping test: could not allocate render target\n");
        return 1;
    }

    if (test_one_frustum_side(&target, "left", 0, -1, 0u) != 0 ||
        test_one_frustum_side(&target, "right", 0, 1, 1u) != 0 ||
        test_one_frustum_side(&target, "top", 1, 1, 2u) != 0 ||
        test_one_frustum_side(&target, "bottom", 1, -1, 0u) != 0) {
        goto done;
    }

    puts("G3D side frustum clipping test: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}

static int test_near_plane_clipping(void)
{
    G3dTarget target;
    G3dVertex tri[3] = { 0 };
    const u32 attr = 0x001F00C0u; /* opaque, draw both faces */
    u32 fully_inside, partially_clipped;
    int result = 1;

    tri[0].x = -FX32_ONE; tri[0].y = -FX32_ONE;
    tri[1].x =  FX32_ONE; tri[1].y = -FX32_ONE;
    tri[2].x = 0;          tri[2].y =  FX32_ONE;
    tri[0].w = tri[1].w = tri[2].w = FX32_ONE;
    tri[0].r = tri[0].g = tri[0].b = 255u;
    tri[1].r = tri[1].g = tri[1].b = 255u;
    tri[2].r = tri[2].g = tri[2].b = 255u;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "near-plane test: could not allocate render target\n");
        return 1;
    }

    /* A primitive entirely behind the near plane must be rejected. */
    tri[0].z = tri[1].z = tri[2].z = -2 * FX32_ONE;
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, tri, 3u, attr, 0u, NULL);
    if (count_drawn_pixels(&target) != 0u) {
        fprintf(stderr, "near-plane test: fully outside polygon was drawn\n");
        goto done;
    }

    /* Two vertices are inside and one outside: the visible part is clipped. */
    tri[0].z = tri[1].z = 0;
    tri[2].z = -2 * FX32_ONE;
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, tri, 3u, attr, 0u, NULL);
    partially_clipped = count_drawn_pixels(&target);
    if (partially_clipped == 0u) {
        fprintf(stderr, "near-plane test: partially visible polygon was rejected\n");
        goto done;
    }

    tri[2].z = 0;
    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_raster_polygon(&target, tri, 3u, attr, 0u, NULL);
    fully_inside = count_drawn_pixels(&target);
    if (fully_inside == 0u || partially_clipped >= fully_inside) {
        fprintf(stderr,
                "near-plane test: clipped coverage %u, full coverage %u\n",
                partially_clipped, fully_inside);
        goto done;
    }

    puts("G3D near-plane clipping test: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}

static int test_far_plane_clipping(void)
{
    G3dTarget target;
    G3dVertex tri[3] = { 0 };
    const u32 attr = 0x001F00C0u; /* opaque, draw both faces */
    u32 drawn;
    int result = 1;

    tri[0].x = -FX32_ONE; tri[0].y = -FX32_ONE;
    tri[1].x =  FX32_ONE; tri[1].y = -FX32_ONE;
    tri[2].x = 0;          tri[2].y =  FX32_ONE;
    tri[0].w = tri[1].w = tri[2].w = FX32_ONE;
    tri[0].z = tri[1].z = 0;
    tri[2].z = 2 * FX32_ONE; /* one vertex is beyond the far plane */
    tri[0].r = tri[0].g = tri[0].b = 255;
    tri[1].r = tri[1].g = tri[1].b = 255;
    tri[2].r = tri[2].g = tri[2].b = 255;

    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "far-plane test: could not allocate render target\n");
        return 1;
    }

    g3d_target_clear(&target, 0, 0, 0, 0);
    g3d_raster_polygon(&target, tri, 3, attr, 0, NULL);
    drawn = count_drawn_pixels(&target);
    if (drawn != 0) {
        fprintf(stderr, "far-plane test: polygon without bit 12 drew %u pixels\n", drawn);
        goto done;
    }

    g3d_target_clear(&target, 0, 0, 0, 0);
    g3d_raster_polygon(&target, tri, 3, attr | (1u << 12), 0, NULL);
    drawn = count_drawn_pixels(&target);
    if (drawn == 0) {
        fprintf(stderr, "far-plane test: bit 12 did not clip and render the polygon\n");
        goto done;
    }

    tri[2].z = 0;
    g3d_target_clear(&target, 0, 0, 0, 0);
    g3d_raster_polygon(&target, tri, 3, attr, 0, NULL);
    if (count_drawn_pixels(&target) == 0) {
        fprintf(stderr, "far-plane test: in-range polygon was rejected\n");
        goto done;
    }

    puts("G3D far-plane clipping test: PASS");
    result = 0;

done:
    g3d_target_free(&target);
    return result;
}


static int test_model_viewport(void)
{
    G3dTarget target;
    G3dVertex vertices[4] = { 0 };
    u32 indices[4] = { 0u, 1u, 2u, 3u };
    G3dPoly polygon = {
        .first = 0u,
        .count = 4u,
        .attr = 0x001F00C0u,
        .viewport = (191u << 24) | (127u << 16)
    };
    G3dShape shape = {
        .first_poly = 0u, .n_polys = 1u,
        .first_vert = 0u, .n_verts = 4u,
        .node = 0u
    };
    G3dModelNode node = { 0 };
    G3dModelDraw draw = { .shape = 0u, .node = 0u };
    G3dModel model = {
        .shapes = &shape, .n_shapes = 1u,
        .nodes = &node, .n_nodes = 1u,
        .draws = &draw, .n_draws = 1u,
        .geom = {
            .verts = vertices, .n_verts = 4u, .cap_verts = 4u,
            .idx = indices, .n_idx = 4u, .cap_idx = 4u,
            .polys = &polygon, .n_polys = 1u, .cap_polys = 1u
        }
    };
    G3dMtx view, projection;
    u32 left = 0, outside = 0, x, y;

    vertices[0].ox = -FX32_ONE; vertices[0].oy = -FX32_ONE;
    vertices[1].ox =  FX32_ONE; vertices[1].oy = -FX32_ONE;
    vertices[2].ox =  FX32_ONE; vertices[2].oy =  FX32_ONE;
    vertices[3].ox = -FX32_ONE; vertices[3].oy =  FX32_ONE;
    for (u32 i = 0; i < 4u; i++) {
        vertices[i].oz = 0;
        vertices[i].r = vertices[i].g = vertices[i].b = 255u;
    }

    g3d_mtx_identity(&node.world);
    g3d_mtx_identity(&view);
    g3d_mtx_identity(&projection);
    if (g3d_target_init(&target, G3D_SCREEN_W, G3D_SCREEN_H) != 0) {
        fprintf(stderr, "model viewport test: could not allocate render target\n");
        return 1;
    }

    g3d_target_clear(&target, 0u, 0u, 0u, 0u);
    g3d_render_model(&target, &model, &view, &projection, NULL);

    for (y = 0; y < G3D_SCREEN_H; y++) {
        for (x = 0; x < G3D_SCREEN_W; x++) {
            const u8 *pixel = target.rgba + (y * G3D_SCREEN_W + x) * 4u;
            if (pixel[3] == 0u) {
                continue;
            }
            if (x < 128u) {
                left++;
            } else {
                outside++;
            }
        }
    }
    g3d_target_free(&target);

    if (left < 10000u || outside != 0u) {
        fprintf(stderr, "model viewport: %u pixels inside, %u outside\n",
                left, outside);
        return 1;
    }

    puts("G3D model viewport test: PASS");
    return 0;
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

    if (test_side_frustum_clipping() != 0 || test_polygon_culling() != 0 ||
        test_near_plane_clipping() != 0 ||
        test_far_plane_clipping() != 0 ||
        test_depth_ordering() != 0 ||
        test_alpha_blending() != 0 || test_translucent_sorting() != 0 ||
        test_raster_division_estimate() != 0) {
        return 1;
    }
    memcpy(scene, commands, sizeof(commands));
    scene[7].p[0] = vertex_xy(-FX32_ONE, -FX32_ONE);
    scene[7].p[1] = 0u;
    scene[8].p[0] = vertex_xy(FX32_ONE, -FX32_ONE);
    scene[8].p[1] = 0u;
    scene[9].p[0] = vertex_xy(0, FX32_ONE);
    scene[9].p[1] = 0u;

    /* The production runtime memory and VRAM are static zero-initialized. */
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
    if (test_viewport_clipping() != 0 ||
        test_viewport_state_per_polygon() != 0 ||
        test_snapshot_quad_viewport() != 0 ||
        test_model_viewport() != 0) {
        return 1;
    }
    return run_textured_quad();
}
