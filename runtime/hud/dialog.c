/* Caixa de diálogo do campo. */
#include "kit.h"

/* A janela original continua visível no quadro de cima? (transições e outras
 * telas podem apagá-la sem avisar) */
static int still_on_screen(const PlatDialog *d, const uint8_t *top, unsigned scale)
{
    unsigned light = 0, total = 0;

    for (unsigned y = 2; y < d->height; y += 4) {
        for (unsigned x = 2; x < d->width; x += 8) {
            unsigned sx = ((unsigned)d->x + x) * scale, sy = ((unsigned)d->y + y) * scale;
            const uint8_t *p;

            if (sx >= 256u * scale || sy >= 192u * scale) continue;
            p = top + ((size_t)sy * 256u * scale + sx) * 4u;
            total++;
            light += p[0] > 200 && p[1] > 200 && p[2] > 200;
        }
    }
    return total && light * 10u > total * 6u;
}

/* Só o texto da janela, recolorido para o painel escuro (fundo = 0 ou 15;
 * cores pares são sombra). */
static void window_text(const PlatDialog *d, int x0, int y0, int zoom)
{
    for (unsigned y = 0; y < d->height; y++) {
        for (unsigned x = 0; x < d->width; x++) {
            unsigned i = d->index[y * d->width + x];
            Rgb c;

            if (i == 0u || i == 15u) continue;
            c = i == 1u ? INK : (i & 1u) ? CRIMSON : (Rgb){196, 188, 170};
            rect(x0 + (int)x * zoom, y0 + (int)y * zoom, zoom, zoom, c, 255);
        }
    }
}

void recipe_dialog(const PlatDialog *d, const uint8_t *top, unsigned scale)
{
    const int panel_y = 532;
    int x0, y0, zoom = 4;

    if (!top || !still_on_screen(d, top, scale)) return;
    /* cobre toda a área da caixa original, que chega esticada */
    rect(0, panel_y, W, H - panel_y, INK, 255);
    round_rect(20, panel_y + 8, W - 40, H - panel_y - 20, 26, (Rgb){70, 132, 150}, 255);
    round_rect(27, panel_y + 15, W - 54, H - panel_y - 34, 20, CREAM, 255);
    diamond(W - 70, H - 46, 9, CRIMSON, 220);
    x0 = (W - (int)d->width * zoom) / 2;
    y0 = panel_y + (H - panel_y - (int)d->height * zoom) / 2;
    window_text(d, x0, y0, zoom);
}

/* Dados do save (cidade, jogador, insígnias, tempo) no canto. */
void recipe_save_info(const PlatDialog *d, const uint8_t *top, unsigned scale)
{
    const int zoom = 4;
    int w = (d->x + (int)d->width + 8) * W / 256 + 8;
    int h = (d->y + (int)d->height + 8) * H / 192 + 8;
    int x0, y0;

    if (!top || !still_on_screen(d, top, scale)) return;
    rect(0, 0, w, h, CREAM, 255);
    rect(w - 8, 0, 8, h, (Rgb){70, 132, 150}, 255);
    rect(0, h - 8, w, 8, (Rgb){70, 132, 150}, 255);
    x0 = (w - (int)d->width * zoom) / 2;
    y0 = (h - (int)d->height * zoom) / 2;
    rect(x0, y0 + 16 * zoom - 4, (int)d->width * zoom, 3, GOLD, 255);
    window_text(d, x0, y0, zoom);
}
