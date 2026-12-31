/*
 * Primeira composição nativa de uma tela para Platinum Resurrection.
 *
 * A abordagem segue o princípio do Eidos: a apresentação é separada da
 * execução do jogo e o toque continua chegando ao touchscreen DS. Este
 * arquivo não contém receitas específicas de Black/White nem depende dos
 * estados internos desses jogos.
 */
#include <stdlib.h>
#include <string.h>
#include "ui.h"

#define DS_W 256
#define DS_H 192

static uint8_t canvas[PLAT_UI_SINGLE_WIDTH * PLAT_UI_SINGLE_HEIGHT * 4];
static int single_mode = -1;

static void fill_rect(int x, int y, int w, int h,
                      uint8_t r, uint8_t g, uint8_t b)
{
    int xx, yy;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > PLAT_UI_SINGLE_WIDTH) w = PLAT_UI_SINGLE_WIDTH - x;
    if (y + h > PLAT_UI_SINGLE_HEIGHT) h = PLAT_UI_SINGLE_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    for (yy = y; yy < y + h; yy++) {
        uint8_t *p = canvas + ((size_t)yy * PLAT_UI_SINGLE_WIDTH + x) * 4u;
        for (xx = 0; xx < w; xx++, p += 4) {
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
        }
    }
}

static void stroke_rect(int x, int y, int w, int h,
                        uint8_t r, uint8_t g, uint8_t b, int thickness)
{
    int i;
    for (i = 0; i < thickness; i++) {
        fill_rect(x + i, y + i, w - 2 * i, 1, r, g, b);
        fill_rect(x + i, y + h - 1 - i, w - 2 * i, 1, r, g, b);
        fill_rect(x + i, y + i, 1, h - 2 * i, r, g, b);
        fill_rect(x + w - 1 - i, y + i, 1, h - 2 * i, r, g, b);
    }
}

/* Escala nearest-neighbour, preservando os pixels originais do DS. */
static void blit_scaled(const uint8_t *src, int src_w, int src_h,
                        int x, int y, int dst_w, int dst_h, int brightness)
{
    int dx, dy;
    if (!src || src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return;

    for (dy = 0; dy < dst_h; dy++) {
        int sy = dy * src_h / dst_h;
        if (y + dy < 0 || y + dy >= PLAT_UI_SINGLE_HEIGHT) continue;
        for (dx = 0; dx < dst_w; dx++) {
            int sx = dx * src_w / dst_w;
            uint8_t *d;
            const uint8_t *s;
            if (x + dx < 0 || x + dx >= PLAT_UI_SINGLE_WIDTH) continue;
            s = src + ((size_t)sy * src_w + sx) * 4u;
            d = canvas + ((size_t)(y + dy) * PLAT_UI_SINGLE_WIDTH + x + dx) * 4u;
            d[0] = (uint8_t)((unsigned)s[0] * (unsigned)brightness / 255u);
            d[1] = (uint8_t)((unsigned)s[1] * (unsigned)brightness / 255u);
            d[2] = (uint8_t)((unsigned)s[2] * (unsigned)brightness / 255u);
            d[3] = 255;
        }
    }
}

int plat_ui_single_enabled(void)
{
    if (single_mode < 0) {
        const char *layout = getenv("PLAT_LAYOUT");
        single_mode = layout &&
            (!strcmp(layout, "single") || !strcmp(layout, "one") ||
             !strcmp(layout, "1"));
    }
    return single_mode;
}

void plat_ui_toggle(void)
{
    single_mode = !plat_ui_single_enabled();
}

const uint8_t *plat_ui_compose(const uint8_t *top, const uint8_t *bottom,
                              int *width, int *height,
                              int *touch_x, int *touch_y,
                              int *touch_width, int *touch_height)
{
    const int world_x = 64;
    const int world_y = 0;
    const int world_w = 384;
    const int world_h = 288;
    const int panel_x = 292;
    const int panel_y = 108;
    const int panel_w = 208;
    const int panel_h = 172;
    const int image_x = 300;
    const int image_y = 128;
    const int image_w = 192;
    const int image_h = 144;

    if (!top || !bottom) return NULL;

    /* Fundo ambiental derivado da cena, escurecido atrás do mundo principal. */
    fill_rect(0, 0, PLAT_UI_SINGLE_WIDTH, PLAT_UI_SINGLE_HEIGHT, 8, 12, 20);
    blit_scaled(top, DS_W, DS_H, 0, 0,
                PLAT_UI_SINGLE_WIDTH, PLAT_UI_SINGLE_HEIGHT, 82);

    /* A imagem principal mantém a proporção 4:3 do DS, sem esticar o mundo. */
    blit_scaled(top, DS_W, DS_H, world_x, world_y, world_w, world_h, 255);

    /* Painel elevado da tela de toque: moldura própria, conteúdo original. */
    fill_rect(panel_x + 5, panel_y + 6, panel_w, panel_h, 5, 8, 14);
    fill_rect(panel_x, panel_y, panel_w, panel_h, 13, 20, 30);
    stroke_rect(panel_x, panel_y, panel_w, panel_h, 72, 102, 125, 2);
    fill_rect(panel_x + 8, panel_y + 8, panel_w - 16, 12, 24, 39, 52);
    fill_rect(panel_x + 14, panel_y + 13, 18, 2, 89, 190, 204);
    fill_rect(panel_x + 36, panel_y + 13, 7, 2, 190, 158, 92);
    fill_rect(panel_x + 48, panel_y + 13, 7, 2, 75, 91, 107);
    stroke_rect(image_x - 1, image_y - 1, image_w + 2, image_h + 2,
                112, 143, 158, 1);
    blit_scaled(bottom, DS_W, DS_H, image_x, image_y, image_w, image_h, 255);

    if (width) *width = PLAT_UI_SINGLE_WIDTH;
    if (height) *height = PLAT_UI_SINGLE_HEIGHT;
    if (touch_x) *touch_x = image_x;
    if (touch_y) *touch_y = image_y;
    if (touch_width) *touch_width = image_w;
    if (touch_height) *touch_height = image_h;
    return canvas;
}
