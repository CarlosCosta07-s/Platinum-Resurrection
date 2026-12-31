/*
 * Composição 16:9 para Platinum Resurrection.
 *
 * O quadro superior já chega com a projeção widescreen aplicada pelo motor
 * GX. O compositor amplia horizontalmente em 2x e verticalmente em 1,5x,
 * preservando a proporção física da cena. A tela de toque permanece em um
 * painel flutuante e continua apontando para as coordenadas DS originais.
 */
#include <stdlib.h>
#include <string.h>

#include "ui.h"

#define DS_W 256u
#define DS_H 192u

#define MAX_CANVAS_W (PLAT_UI_SINGLE_WIDTH * PLAT_UI_MAX_SCALE)
#define MAX_CANVAS_H (PLAT_UI_SINGLE_HEIGHT * PLAT_UI_MAX_SCALE)

static uint8_t canvas[(size_t)MAX_CANVAS_W * MAX_CANVAS_H * 4u];
static unsigned canvas_width = PLAT_UI_SINGLE_WIDTH;
static unsigned canvas_height = PLAT_UI_SINGLE_HEIGHT;
static int single_mode = -1;

static void fill_rect(int x, int y, int w, int h,
                      uint8_t r, uint8_t g, uint8_t b)
{
    int xx, yy;

    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)canvas_width) w = (int)canvas_width - x;
    if (y + h > (int)canvas_height) h = (int)canvas_height - y;
    if (w <= 0 || h <= 0) return;

    for (yy = y; yy < y + h; yy++) {
        uint8_t *p = canvas + ((size_t)yy * canvas_width + (unsigned)x) * 4u;
        for (xx = 0; xx < w; xx++, p += 4) {
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = 255;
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

/*
 * Converte o quadro DS para o quadro panorâmico por nearest-neighbour.
 * Os fatores são fixos (2x na horizontal, 1,5x na vertical), por isso
 * evitamos divisão por pixel e não fazemos uma segunda cópia desfocada
 * do cenário para preencher as laterais.
 */
static void blit_widescreen_world(const uint8_t *src, unsigned scale)
{
    const unsigned src_w = DS_W * scale;
    const unsigned dst_w = PLAT_UI_SINGLE_WIDTH * scale;
    const unsigned dst_h = PLAT_UI_SINGLE_HEIGHT * scale;
    unsigned y, x;

    for (y = 0; y < dst_h; y++) {
        const unsigned sy = y * 2u / 3u;
        const uint8_t *s = src + (size_t)sy * src_w * 4u;
        uint8_t *d = canvas + (size_t)y * dst_w * 4u;

        for (x = 0; x < src_w; x++, s += 4u, d += 8u) {
            memcpy(d, s, 4u);
            memcpy(d + 4u, s, 4u);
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
                              unsigned source_scale, int menu_focus,
                              int *width, int *height,
                              int *touch_x, int *touch_y,
                              int *touch_width, int *touch_height)
{
    const int s = source_scale == 2u ? 2 : 1;
    /* A tela inferior cresce quando o menu nativo está aberto. */
    const int panel_x = (menu_focus ? 260 : 292) * s;
    const int panel_y = (menu_focus ? 90 : 108) * s;
    const int panel_w = (menu_focus ? 242 : 208) * s;
    const int panel_h = (menu_focus ? 184 : 172) * s;
    const int image_x = (menu_focus ? 266 : 300) * s;
    const int image_y = (menu_focus ? 96 : 128) * s;
    const int image_w = (menu_focus ? 230 : 192) * s;
    const int image_h = (menu_focus ? 172 : 144) * s;

    if (top == NULL || bottom == NULL) return NULL;

    canvas_width = PLAT_UI_SINGLE_WIDTH * (unsigned)s;
    canvas_height = PLAT_UI_SINGLE_HEIGHT * (unsigned)s;

    /* O mundo cobre toda a janela: não há barras nem cenário duplicado. */
    blit_widescreen_world(top, (unsigned)s);

    /* Painel da tela de toque, com sombra e moldura em escala independente. */
    fill_rect(panel_x + 5 * s, panel_y + 6 * s, panel_w, panel_h, 5, 8, 14);
    fill_rect(panel_x, panel_y, panel_w, panel_h, 34, 57, 76);
    stroke_rect(panel_x, panel_y, panel_w, panel_h, 218, 231, 238, 2 * s);
    fill_rect(panel_x + 7 * s, panel_y + 7 * s, panel_w - 14 * s,
              10 * s, 91, 129, 153);
    fill_rect(panel_x + 13 * s, panel_y + 11 * s, 18 * s, 2 * s,
              232, 219, 176);
    fill_rect(panel_x + 37 * s, panel_y + 11 * s, 7 * s, 2 * s,
              168, 190, 203);
    fill_rect(panel_x + 49 * s, panel_y + 11 * s, 7 * s, 2 * s,
              168, 190, 203);
    stroke_rect(image_x - s, image_y - s, image_w + 2 * s, image_h + 2 * s,
                112, 143, 158, s);
    {
        const unsigned src_w = DS_W * (unsigned)s;
        const unsigned src_h = DS_H * (unsigned)s;
        unsigned y, x;

        /* A tela inferior é ampliada no painel sem alterar suas coordenadas DS. */
        for (y = 0; y < (unsigned)image_h; y++) {
            unsigned sy = y * src_h / (unsigned)image_h;
            const uint8_t *sp = bottom + (size_t)sy * src_w * 4u;
            uint8_t *dp = canvas +
                ((size_t)(image_y + (int)y) * canvas_width + (unsigned)image_x) * 4u;
            for (x = 0; x < (unsigned)image_w; x++) {
                unsigned sx = x * src_w / (unsigned)image_w;
                memcpy(dp + (size_t)x * 4u, sp + (size_t)sx * 4u, 4u);
            }
        }
    }

    if (width) {
        *width = (int)canvas_width;
    }
    if (height) {
        *height = (int)canvas_height;
    }
    if (touch_x) {
        *touch_x = image_x;
    }
    if (touch_y) {
        *touch_y = image_y;
    }
    if (touch_width) {
        *touch_width = image_w;
    }
    if (touch_height) {
        *touch_height = image_h;
    }
    return canvas;
}
