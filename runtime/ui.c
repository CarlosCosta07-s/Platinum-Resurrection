#include <stdlib.h>
#include <string.h>

#include "ui.h"

#define DS_W 256
#define DS_H 192
#define W PLAT_UI_SINGLE_WIDTH
#define H PLAT_UI_SINGLE_HEIGHT

static uint8_t canvas[(size_t)W * H * 4u];
static int single_mode = -1;

int plat_ui_single_enabled(void)
{
    if (single_mode < 0) {
        const char *layout = getenv("PLAT_LAYOUT");
        single_mode = !(layout && (!strcmp(layout, "dual") ||
                                   !strcmp(layout, "two") || !strcmp(layout, "2")));
    }
    return single_mode;
}

void plat_ui_set_single(int enabled)
{
    single_mode = enabled ? 1 : 0;
}

void plat_ui_toggle(void)
{
    plat_ui_set_single(!plat_ui_single_enabled());
}

PlatLayout plat_ui_layout(int field, int show_touch)
{
    PlatLayout l = {0, 0, W, H, 0, 0, 0, 0};

    if (field) {
        if (show_touch) {
            l.bottom_w = DS_W * 2;
            l.bottom_h = DS_H * 2;
            l.bottom_x = W - l.bottom_w - 24;
            l.bottom_y = H - l.bottom_h - 24;
        }
    } else {
        l.top_w = DS_W * 3;
        l.top_h = DS_H * 3;
        l.top_y = (H - l.top_h) / 2;
        l.bottom_w = DS_W * 2;
        l.bottom_h = DS_H * 2;
        l.bottom_x = l.top_w;
        l.bottom_y = (H - l.bottom_h) / 2;
    }
    return l;
}

/* Ampliação nearest-neighbour; a tabela de colunas evita divisões por pixel. */
static void blit(const uint8_t *src, int src_w, int src_h,
                 int x, int y, int w, int h)
{
    int column[W];
    int xx, yy, last = -1;

    for (xx = 0; xx < w; xx++) column[xx] = xx * src_w / w * 4;
    for (yy = 0; yy < h; yy++) {
        int sy = yy * src_h / h;
        uint8_t *d = canvas + ((size_t)(y + yy) * W + (size_t)x) * 4u;
        if (sy == last) {
            memcpy(d, d - (size_t)W * 4u, (size_t)w * 4u);
            continue;
        }
        last = sy;
        {
            const uint8_t *s = src + (size_t)sy * (size_t)src_w * 4u;
            for (xx = 0; xx < w; xx++) memcpy(d + xx * 4, s + column[xx], 4u);
        }
    }
}

uint8_t *plat_ui_compose(const uint8_t *top, const uint8_t *bottom,
                         unsigned source_scale, const PlatLayout *l)
{
    const int s = source_scale == 2u ? 2 : 1;
    size_t i;

    if (top == NULL || bottom == NULL || l == NULL) return NULL;

    if (l->top_w != W || l->top_h != H) {
        for (i = 0; i < sizeof canvas; i += 4u) {
            canvas[i] = 22; canvas[i + 1] = 24; canvas[i + 2] = 28;
            canvas[i + 3] = 255;
        }
    }
    blit(top, DS_W * s, DS_H * s, l->top_x, l->top_y, l->top_w, l->top_h);
    if (l->bottom_w > 0)
        blit(bottom, DS_W * s, DS_H * s,
             l->bottom_x, l->bottom_y, l->bottom_w, l->bottom_h);
    return canvas;
}
