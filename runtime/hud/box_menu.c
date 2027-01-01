#include "kit.h"

/* Converte um retângulo de janela DS para o quadro final. */
static void map_window(const PlatView *v, const PlatLayout *l,
                       int *x, int *y, int *w, int *h)
{
    int bottom = v->screen == 1u && l->bottom_w > 0;
    int ox = bottom ? l->bottom_x : l->top_x, oy = bottom ? l->bottom_y : l->top_y;
    int sw = bottom ? l->bottom_w : l->top_w, sh = bottom ? l->bottom_h : l->top_h;

    *x = ox + v->x * sw / 256;
    *y = oy + v->y * sh / 192;
    *w = v->width * sw / 256;
    *h = v->height * sh / 192;
}

/* Menus de escolha e listas: a caixa nova sempre cobre a janela original. */
void recipe_box_menu(const PlatView *v, const PlatLayout *l)
{
    int ox, oy, ow, oh, x, y, w, h, right, low;
    unsigned columns = v->kind == PLAT_VIEW_CHOICE && v->columns ? v->columns : 1u;
    unsigned rows = v->kind == PLAT_VIEW_CHOICE && v->rows ? v->rows : v->count;
    int cell_w = 320, row_h, fx, fy;

    if (rows == 0u) return;
    map_window(v, l, &ox, &oy, &ow, &oh);
    for (unsigned i = 0; i < v->count; i++) {
        int need = text_width(&FONT_BODY, v->labels[i]) + 100;
        if (need > cell_w) cell_w = need;
    }
    w = cell_w * (int)columns + 24;
    /* a moldura original sobra 8 pixels DS para cada lado da janela */
    fx = 8 * l->top_w / 256 + 4;
    fy = 8 * l->top_h / 192 + 4;
    if (w < ow + 2 * fx) w = ow + 2 * fx;
    row_h = 58;
    if ((int)rows * row_h + 24 > H - 40) row_h = (H - 64) / (int)rows;
    h = (int)rows * row_h + 24;
    if (h < oh + 2 * fy) h = oh + 2 * fy;
    right = ox + ow + fx;
    low = oy + oh + fy;
    x = right - w;
    y = low - h;
    if (x < 8) x = 8;
    if (y < 8) y = 8;
    if (x + w > W) x = W - w;
    if (y + h > H) y = H - h;

    plate(x, y, w, h, 14, PLATINUM, SLATE, 255);
    plate(x + 2, y + 2, w - 4, h - 4, 13, CHARCOAL, INK, 255);
    cell_w = (w - 24) / (int)columns;
    for (unsigned i = 0; i < v->count; i++) {
        int cx = x + 12 + (int)(i / rows) * cell_w;
        int cy = y + 12 + (int)(i % rows) * row_h;
        int selected = i == v->cursor && !v->headers[i];

        if (selected) brush(cx + 4, cy + 3, cell_w - 8, row_h - 6);
        text(v->headers[i] ? &FONT_SMALL : &FONT_BODY, cx + 28,
             cy + row_h / 2 - (v->headers[i] ? FONT_SMALL.line : FONT_BODY.line) / 2,
             v->labels[i], v->headers[i] ? GOLD : selected ? INK : WHITE,
             cell_w - 56);
    }
}
