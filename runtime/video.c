/*
 * Imagem: monta as duas telas com o compositor 2D do eidos, mostra na janela
 * e, com PLAT_SHOTS=pasta (PLAT_EVERY=n), grava PNG.
 * A camada 3D é renderizada pelo mecanismo GX antes da composição 2D.
 */
#include <stdlib.h>
#include <string.h>
#include "g2d.h"
#include "g3d.h"
#include "hw3d.h"
#include "host.h"
#include "plat_thread.h"
#include "prof.h"
#include "port.h"
#include "ui.h"

/* ganchos do eidos que não se aplicam aqui */
long bw_arc_member_size(BwArcFile *arc, u32 member) { (void)arc; (void)member; return -1; }
long bw_arc_read_member(BwArcFile *arc, u32 member, void *dst, u32 size)
{
    (void)arc; (void)member; (void)dst; (void)size;
    return -1;
}
const G3dTexture *g3d_texarchive_get(G3dTexArchive *ar, const char *name)
{
    (void)ar; (void)name;       /* carregador de modelos do eidos, sem uso aqui */
    return 0;
}
void bw_shared_lock(void) {}
void bw_shared_unlock(void) {}
unsigned long long eidos_prof_begin(void) { return 0; }
void eidos_prof_end(int phase, unsigned long long t0) { (void)phase; (void)t0; }
unsigned g2d_par_workers(void) { return 0; }   /* uma faixa só */
void g2d_par_run(unsigned n, void (*fn)(void *, unsigned), void *ctx)
{
    for (unsigned i = 0; i < n; i++) fn(ctx, i);   /* sem threads por enquanto */
}

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1));
    }
    return c;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v;
}

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t b[4]; 
    be32(b, n); fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f); fwrite(data, 1, n, f);
    be32(b, ~crc(crc(0xFFFFFFFFu, (const uint8_t *)type, 4), data, n)); fwrite(b, 1, 4, f);
}

/* PNG sem compressão (blocos "stored"): dispensa a zlib. */
static void write_png(const char *path, const uint8_t *rgba, unsigned w, unsigned h)
{
    size_t raw = (size_t)h * (1 + 3 * w), z = 2 + raw + 5 * (raw / 65535 + 1) + 4;
    uint8_t *lines = malloc(raw), *out = malloc(z), head[13] = {0};
    FILE *f = fopen(path, "wb");
    if (!lines || !out || !f) { perror(path); goto done; }
    for (unsigned y = 0; y < h; y++) {
        uint8_t *row = lines + y * (1 + 3 * w);
        *row++ = 0;
        for (unsigned x = 0; x < w; x++) memcpy(row + 3 * x, rgba + 4 * (y * w + x), 3);
    }
    size_t o = 0;
    out[o++] = 0x78; out[o++] = 0x01;
    for (size_t at = 0; at < raw; at += 65535) {
        size_t n = raw - at < 65535 ? raw - at : 65535;
        out[o++] = at + n == raw;
        out[o++] = n & 255; out[o++] = n >> 8;
        out[o++] = ~n & 255; out[o++] = ~n >> 8 & 255;
        memcpy(out + o, lines + at, n);
        o += n;
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) { a = (a + lines[i]) % 65521; b = (b + a) % 65521; }
    be32(out + o, b << 16 | a); o += 4;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    be32(head, w); be32(head + 4, h); head[8] = 8; head[9] = 2;
    chunk(f, "IHDR", head, 13);
    chunk(f, "IDAT", out, (uint32_t)o);
    chunk(f, "IEND", head, 0);
done:
    if (f) fclose(f);
    free(lines);
    free(out);
}

void video_frame(unsigned long frame)
{
    static uint8_t screens[2][256 * 192 * 4];
    const char *dir = getenv("PLAT_SHOTS"), *every = getenv("PLAT_EVERY");
    unsigned long step = every ? strtoul(every, 0, 10) : 600;
    int shot = dir && step && frame % step == 0;
    g3d_hw_flush();                 /* o FIFO também avança no modo headless */
    if (!shot && !window_active()) return;
    uint32_t unsupported[2] = { 0, 0 };
    if (g2d_hw_render_dsmem(g3d_hw_frame(), screens[0], screens[1], unsupported)) return;
    if (shot) {
        char path[1024];
        snprintf(path, sizeof path, "%s/quadro%06lu.png", dir, frame);
        write_png(path, screens[0], 256, 384);   /* tela de cima e de baixo */
    }
    if (window_active()) {
        if (plat_ui_single_enabled()) {
            int width, height, tx, ty, tw, th;
            const uint8_t *composed = plat_ui_compose(screens[0], screens[1],
                                                       &width, &height, &tx, &ty, &tw, &th);
            if (composed) window_frame_ex(composed, width, height, tx, ty, tw, th);
        } else {
            window_frame(screens[0]);
        }
    }
}
