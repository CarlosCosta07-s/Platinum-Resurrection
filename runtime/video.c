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
#include "native_menu.h"
#include "hud.h"
#include "hud/kit.h"

/* Paletas dos Pokémon do fundo (tabela do jogo) e ícone da Poké Ball. */
static const uint32_t icon_palette_table = 0x020F0780u; /* sPokemonIconPaletteIndex */

static void update_backdrop_art(void)
{
    uint8_t palettes[KIT_MASCOTS] = {0};
    unsigned ball = 0, ball_palette = 0;

    for (int i = 0; i < KIT_MASCOTS; i++)
            palettes[i] = mem_r8(icon_palette_table + kit_mascot_species[i]);
    plat_native_menu_item_art(4u, &ball, &ball_palette);   /* Poké Ball */
    kit_backdrop_art(palettes, ball, ball_palette);
}
#include "camera.h"
#include "title_scene.h"
#include "dialog.h"
#include "card.h"
#include "options.h"
#include "settings.h"
#include "quality.h"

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
unsigned g2d_par_workers(void) { return 0; }   /* uma faixa só */
void g2d_par_run(unsigned n, void (*fn)(void *, unsigned), void *ctx)
{
    for (unsigned i = 0; i < n; i++) fn(ctx, i);   /* sem threads por enquanto */
}

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) {
        c ^= *p++ ;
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

#define MAX_RENDER_SCALE 2u
#define MAX_SCREEN_W (256u * MAX_RENDER_SCALE)
#define MAX_SCREEN_H (192u * MAX_RENDER_SCALE)

static uint8_t stacked_screens[MAX_SCREEN_W * MAX_SCREEN_H * 2u * 4u];

static void stack_screens(const uint8_t *top, const uint8_t *bottom,
                          unsigned width, unsigned height)
{
    size_t row_bytes = (size_t)width * 4u;
    unsigned y;

    for (y = 0; y < height; y++) {
        memcpy(stacked_screens + (size_t)y * row_bytes,
               top + (size_t)y * row_bytes, row_bytes);
        memcpy(stacked_screens + (size_t)(height + y) * row_bytes,
               bottom + (size_t)y * row_bytes, row_bytes);
    }
}

void video_frame(unsigned long frame)
{
    static uint8_t top[MAX_SCREEN_W * MAX_SCREEN_H * 4u];
    static uint8_t bottom[MAX_SCREEN_W * MAX_SCREEN_H * 4u];
    static unsigned long long last_frame_end;
    const char *dir = getenv("PLAT_SHOTS"), *every = getenv("PLAT_EVERY");
    unsigned long step = every ? strtoul(every, 0, 10) : 600;
    unsigned scale = g3d_hw_frame_scale();
    unsigned width, height;
    unsigned long long render_start = eidos_prof_begin();
    unsigned long long phase_start;
    int shot = dir && step && frame % step == 0;

    if (last_frame_end != 0) {
        eidos_prof_end(EIDOS_PROF_GAME, last_frame_end);
        last_frame_end = 0;
    }

    phase_start = eidos_prof_begin();
    g3d_hw_flush();                 /* o FIFO também avança no modo headless */
    eidos_prof_end(EIDOS_PROF_G3D, phase_start);

    /* as opções valem na hora */
    plat_quality_set((unsigned)plat_setting(PLAT_SET_SCALE_3D) + 1u);
    plat_camera_set((unsigned)plat_setting(PLAT_SET_CAMERA));
    if (!shot && !window_active()) goto frame_done;
    if (scale < 1u || scale > MAX_RENDER_SCALE) scale = 1u;

    width = 256u * scale;
    height = 192u * scale;
    uint32_t unsupported[2] = { 0, 0 };
    phase_start = eidos_prof_begin();
    if (g2d_hw_render_dsmem_scaled(scale, g3d_hw_frame(), top, bottom,
                                   unsupported)) {
        eidos_prof_end(EIDOS_PROF_MAIN, phase_start);
        goto frame_done;
    }
    eidos_prof_end(EIDOS_PROF_MAIN, phase_start);

    if (plat_ui_single_enabled()) {
        PlatView view;
        PlatLayout layout;
        uint8_t *composed;
        unsigned cursor_x = 0, cursor_y = 0;
        int field = plat_native_menu_field_active();
        int cursor, show_touch;

        /* A câmera 16:9 só vale para o mundo em tela cheia. */
        plat_camera_apply(field || plat_title_scene() == PLAT_SCENE_TITLE);
        plat_native_menu_view(&view);
        cursor = window_active() && window_touch_cursor(&cursor_x, &cursor_y);
        show_touch = cursor || (window_active() && window_touch_shown()) ||
                     (view.kind == PLAT_VIEW_CHOICE && view.screen == 1u) ||
                     (view.kind == PLAT_VIEW_LIST && view.screen == 1u);
        layout = plat_ui_layout(field, show_touch);

        phase_start = eidos_prof_begin();
        composed = plat_ui_compose(top, bottom, scale, &layout);
        update_backdrop_art();
        if (field && (view.kind == PLAT_VIEW_NONE || view.kind == PLAT_VIEW_CHOICE)) {
            static PlatDialog dialog;
            kit_target(composed);
            if (plat_dialog_read(&dialog)) recipe_dialog(&dialog, top, scale);
            if (plat_dialog_read_save_info(&dialog))
                recipe_save_info(&dialog, top, scale);
        } else if (!field) {
            plat_dialog_reset();
        }
        plat_hud_draw(composed, &view, &layout, top, scale);
        if (plat_title_scene() != PLAT_SCENE_NONE) {
            plat_title_draw(composed);       /* substitui o quadro inteiro */
            layout.bottom_w = 0;
        }
        /* com a tela de toque aberta (C) fica a ficha original, para polir */
        if (!show_touch) {
            static PlatCard card;
            plat_card_view(&card, top, bottom, scale);
            if (card.show) {
                kit_target(composed);
                recipe_card(&card);
                layout.bottom_w = 0;
            }
        }
        {
            PlatOptionsView options;
            plat_options_view(&options);
            if (options.open) {
                kit_target(composed);
                recipe_options(&options);
                layout.bottom_w = 0;
                cursor = 0;
            }
        }
        if (cursor) plat_hud_draw_cursor(composed, &layout, cursor_x, cursor_y);
        eidos_prof_end(EIDOS_PROF_UI, phase_start);

        if (shot) {
            char path[1024];
            snprintf(path, sizeof path, "%s/quadro%06lu.png", dir, frame);
            write_png(path, composed, PLAT_UI_SINGLE_WIDTH, PLAT_UI_SINGLE_HEIGHT);
        }
        if (window_active()) {
            if (layout.bottom_w > 0)
                window_frame_ex(composed, PLAT_UI_SINGLE_WIDTH, PLAT_UI_SINGLE_HEIGHT,
                                layout.bottom_x, layout.bottom_y,
                                layout.bottom_w, layout.bottom_h);
            else   /* escondida: retângulo de toque fora do quadro */
                window_frame_ex(composed, PLAT_UI_SINGLE_WIDTH, PLAT_UI_SINGLE_HEIGHT,
                                -10, -10, 1, 1);
        }
    } else {
        /* Duas telas: aparência original do DS com as molduras antigas. */
        plat_camera_apply(0);
        plat_native_menu_render(bottom, width, height, scale);
        plat_native_menu_render_standard(top, width, height, scale, 0);
        plat_native_menu_render_standard(bottom, width, height, scale, 1);
        plat_native_menu_render_list(top, width, height, scale, 0);
        plat_native_menu_render_list(bottom, width, height, scale, 1);

        stack_screens(top, bottom, width, height);
        if (shot) {
            char path[1024];
            snprintf(path, sizeof path, "%s/quadro%06lu.png", dir, frame);
            write_png(path, stacked_screens, width, height * 2u);
        }
        if (window_active())
            window_frame_ex(stacked_screens, (int)width, (int)(height * 2u),
                            0, (int)height, (int)width, (int)height);
    }

frame_done:
    plat_native_menu_advance_frame();
    plat_title_advance_frame();
    plat_options_advance_frame();
    plat_card_advance_frame();
    eidos_prof_end(EIDOS_PROF_RENDER, render_start);
    eidos_prof_frame(frame);
    last_frame_end = eidos_prof_begin();
}
