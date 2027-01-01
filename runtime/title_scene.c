#include "title_scene.h"

#include <stdlib.h>
#include <string.h>

#include "g2d.h"
#include "hud.h"
#include "hw3d.h"
#include "native_menu.h"
#include "rt.h"
#include "ui.h"

/* ApplicationManager: template{init,main,exit,overlay}, execState, procState,
 * args, data. */
#define APP_TEMPLATE_MAIN 4u
#define APP_STATE 20u
#define APP_DATA 28u

#define TITLE_STATE_MAIN 3u
#define TITLE_STATE_EXIT 4u
#define MENU_STATE_SELECT 5u
#define MENU_STATE_EXIT 7u
#define MENU_STATE_TRANSITION 8u

/* MainMenuAppData */
#define MM_SAVE_POKEDEX 8u
#define MM_TRAINER 12u
#define MM_PLAYTIME 16u
#define MM_POKEDEX_OBTAINED 76u
#define MM_BADGES 80u
#define MM_FOCUSED 84u
#define MM_WINDOWS 92u
#define MM_WINDOW_SIZE 16u
#define MM_WINDOW_PIXELS 12u

#define REG_DISPCNT 0x0000u
#define REG_MASTER_A 0x006Cu
#define REG_DISPCAPCNT 0x0064u
#define REG_POWCNT1 0x0304u
#define REG_SUB 0x1000u
#define REG_MASTER_B 0x106Cu
#define IO_SIZE 0x1070u

static uint32_t title_entry, menu_entry;
static uint64_t frame_number, seen_frame;
static PlatScene scene;
static uint8_t logo[PLAT_LOGO_W * PLAT_LOGO_H * 4];
static int have_logo, have_backdrop;
static uint8_t *backdrop;
static unsigned backdrop_scale, backdrop_capacity;

static int in_ram(uint32_t a, uint32_t size)
{
    return a >= 0x02000000u && a < 0x02400000u && size <= 0x02400000u - a;
}

void plat_title_init(uint32_t title_main, uint32_t main_menu_main)
{
    title_entry = title_main;
    menu_entry = main_menu_main;
}

static void read_main_menu(uint32_t data)
{
    uint32_t trainer, playtime, dex, focused;
    unsigned i, written = 0;

    if (!in_ram(data, MM_WINDOWS + PLAT_MAIN_MENU_OPTIONS * MM_WINDOW_SIZE))
        return;
    focused = mem_r32(data + MM_FOCUSED);
    if (focused >= PLAT_MAIN_MENU_OPTIONS) return;
    memset(scene.shown, 0, sizeof scene.shown);
    for (i = 0; i < PLAT_MAIN_MENU_OPTIONS; i++) {
        uint32_t window = data + MM_WINDOWS + i * MM_WINDOW_SIZE;
        scene.shown[i] = mem_r32(window + MM_WINDOW_PIXELS) != 0u;
        written += scene.shown[i];
    }
    if (!written || !scene.shown[focused]) return;
    scene.focused = focused;

    scene.pokedex = mem_r32(data + MM_POKEDEX_OBTAINED) != 0u;
    scene.badges = mem_r32(data + MM_BADGES);
    if (scene.badges > 8u) scene.badges = 8u;

    trainer = mem_r32(data + MM_TRAINER);
    scene.name[0] = '\0';
    if (in_ram(trainer, 28u)) {
        for (i = 0; i < 7u; i++) {
            uint16_t code = mem_r16(trainer + i * 2u);
            if (code == 0xFFFFu) break;
            scene.name[i] = plat_decode_char(code);
        }
        scene.name[i] = '\0';
        scene.money = mem_r32(trainer + 20u);
        scene.female = mem_r8(trainer + 24u) != 0u;
    }
    playtime = mem_r32(data + MM_PLAYTIME);
    if (in_ram(playtime, 4u)) {
        scene.hours = mem_r16(playtime);
        scene.minutes = mem_r8(playtime + 2u);
    }
    /* Pokedex: magic, caught[16], seen[16]. */
    dex = mem_r32(data + MM_SAVE_POKEDEX);
    scene.seen = 0;
    if (in_ram(dex, 4u + 32u * 4u))
        for (i = 0; i < 16u; i++)
            scene.seen += (unsigned)__builtin_popcount(mem_r32(dex + 68u + i * 4u));

    scene.kind = PLAT_SCENE_MAIN_MENU;
    seen_frame = frame_number;
}

void plat_title_observe(uint32_t pc, uint32_t app_manager)
{
    uint32_t state;

    if (pc != title_entry && pc != menu_entry) return;
    if (!pc || !in_ram(app_manager, APP_DATA + 4u)) return;
    /* As sobreposições reaproveitam endereços: confere o modelo do app. */
    if ((mem_r32(app_manager + APP_TEMPLATE_MAIN) & ~1u) != (pc & ~1u)) return;
    state = mem_r32(app_manager + APP_STATE);

    if (pc == title_entry) {
        if (state != TITLE_STATE_MAIN && state != TITLE_STATE_EXIT) return;
        scene.kind = PLAT_SCENE_TITLE;
        seen_frame = frame_number;
    } else if (state == MENU_STATE_SELECT || state == MENU_STATE_EXIT ||
               state == MENU_STATE_TRANSITION) {
        read_main_menu(mem_r32(app_manager + APP_DATA));
    }
}

PlatSceneKind plat_title_scene(void)
{
    if (frame_number - seen_frame > 3u) return PLAT_SCENE_NONE;
    return scene.kind;
}

void plat_title_advance_frame(void) { frame_number++; }

static uint16_t read16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void write16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* Brilho mestre do DS (clareia ou escurece a tela inteira). */
static void master_brightness(uint8_t *rgba, size_t pixels, unsigned reg)
{
    unsigned mode = reg >> 14, f = reg & 31u;

    if (f > 16u) f = 16u;
    if ((mode != 1u && mode != 2u) || !f) return;
    for (size_t i = 0; i < pixels; i++) {
        for (unsigned c = 0; c < 3u; c++) {
            uint8_t *p = rgba + i * 4u + c;
            *p = (uint8_t)(mode == 1u ? *p + (255u - *p) * f / 16u
                                      : *p - *p * f / 16u);
        }
    }
}

/*
 * Redesenha a tela de título com o compositor 2D sobre uma cópia dos
 * registradores: a engine principal só com o 3D (Giratina, sem as bordas) e
 * a secundária só com o logotipo, sobre preto e sobre branco. A diferença
 * entre as duas passadas é a transparência do logotipo.
 */
static void capture_title(void)
{
    static uint8_t io[IO_SIZE], pal[2048];
    static uint8_t black[PLAT_LOGO_W * PLAT_LOGO_H * 4], white[sizeof black];
    G2dHwState hw;
    uint32_t dispcnt;
    unsigned scale = g3d_hw_frame_scale(), master_a, master_b;
    size_t pixels;

    if (scale < 1u || scale > 4u) scale = 1u;
    pixels = (size_t)256u * scale * 192u * scale;
    if (backdrop_capacity < scale) {
        uint8_t *grown = realloc(backdrop, pixels * 8u);   /* + tela descartada */
        if (!grown) return;
        backdrop = grown;
        backdrop_capacity = scale;
    }

    g2d_hw_state_from_dsmem(&hw);
    memcpy(io, hw.io, sizeof io);
    memcpy(pal, hw.pal, sizeof pal);
    master_a = read16(io + REG_MASTER_A);
    master_b = read16(io + REG_MASTER_B);
    scene.press_start = (read16(io + REG_SUB + REG_DISPCNT) & 0x100u) != 0u;

    dispcnt = read16(io + REG_DISPCNT);              /* só o BG0 (3D) */
    write16(io + REG_DISPCNT, dispcnt & ~0xFE00u);
    dispcnt = read16(io + REG_SUB + REG_DISPCNT);    /* só o BG2 (logo) */
    write16(io + REG_SUB + REG_DISPCNT, (dispcnt & ~0xFB00u) | 0x400u);
    write16(io + REG_DISPCAPCNT + 2u, 0);
    write16(io + REG_MASTER_B, 0);
    write16(io + REG_POWCNT1, read16(io + REG_POWCNT1) | 0x8000u);
    write16(pal, 0);
    hw.io = io;
    hw.pal = pal;

    write16(pal + 0x400, 0);
    if (g2d_hw_render_scaled(&hw, scale, g3d_hw_frame(), backdrop, backdrop + pixels * 4u, NULL) ||
        g2d_hw_render_engine(&hw, G2D_HW_SUB, NULL, black, NULL))
        return;
    write16(pal + 0x400, 0x7FFF);
    if (g2d_hw_render_engine(&hw, G2D_HW_SUB, NULL, white, NULL)) return;

    for (size_t i = 0; i < PLAT_LOGO_W * PLAT_LOGO_H; i++) {
        const uint8_t *b = black + i * 4u, *w = white + i * 4u;
        int alpha = 255 - ((w[0] - b[0]) + (w[1] - b[1]) + (w[2] - b[2])) / 3;

        if (alpha < 8) alpha = 0;
        if (alpha > 255) alpha = 255;
        for (unsigned c = 0; c < 3u; c++) {
            int v = alpha ? b[c] * 255 / alpha : 0;
            logo[i * 4u + c] = (uint8_t)(v > 255 ? 255 : v);
        }
        logo[i * 4u + 3u] = (uint8_t)alpha;
    }
    master_brightness(logo, PLAT_LOGO_W * PLAT_LOGO_H, master_b);
    master_brightness(backdrop, pixels, master_a);
    backdrop_scale = scale;
    have_logo = have_backdrop = 1;
}

void plat_title_draw(uint8_t *canvas)
{
    PlatScene view;

    scene.kind = plat_title_scene() == PLAT_SCENE_NONE ? PLAT_SCENE_NONE : scene.kind;
    if (scene.kind == PLAT_SCENE_NONE) return;
    if (scene.kind == PLAT_SCENE_TITLE) capture_title();
    view = scene;
    view.logo = have_logo ? logo : NULL;
    view.backdrop = have_backdrop ? backdrop : NULL;
    view.backdrop_scale = backdrop_scale;
    plat_hud_draw_scene(canvas, &view);
    /* O menu principal acompanha os esmaecimentos do jogo. */
    if (scene.kind == PLAT_SCENE_MAIN_MENU) {
        G2dHwState hw;
        g2d_hw_state_from_dsmem(&hw);
        master_brightness(canvas, PLAT_UI_SINGLE_WIDTH * PLAT_UI_SINGLE_HEIGHT,
                          read16(hw.io + REG_MASTER_A));
    }
}
