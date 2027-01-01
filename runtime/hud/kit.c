/*
 * Sistema visual: carvão translúcido, seleção em faixa creme "pincelada" e
 * botões redondos. Os ícones são os originais, lidos da ROM do jogador.
 */
#include "kit.h"

static uint8_t *cv;

void kit_target(uint8_t *canvas) { cv = canvas; }

void pixel(int x, int y, Rgb c, unsigned a)
{
    uint8_t *p;

    if (x < 0 || y < 0 || x >= W || y >= H || a == 0u) return;
    p = cv + ((size_t)y * W + (size_t)x) * 4u;
    p[0] = (uint8_t)((c.r * a + p[0] * (255u - a)) / 255u);
    p[1] = (uint8_t)((c.g * a + p[1] * (255u - a)) / 255u);
    p[2] = (uint8_t)((c.b * a + p[2] * (255u - a)) / 255u);
    p[3] = 255;
}

void rect(int x, int y, int w, int h, Rgb c, unsigned a)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) pixel(xx, yy, c, a);
}

void round_rect(int x, int y, int w, int h, int r, Rgb c, unsigned a)
{
    for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
            int dx = xx < r ? r - xx : xx >= w - r ? xx - (w - r - 1) : 0;
            int dy = yy < r ? r - yy : yy >= h - r ? yy - (h - r - 1) : 0;
            if (dx * dx + dy * dy <= r * r) pixel(x + xx, y + yy, c, a);
        }
    }
}

void disc(int cx, int cy, int r, Rgb c, unsigned a)
{
    round_rect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, c, a);
}

/* Faixa de seleção com a ponta direita irregular. */
void brush(int x, int y, int w, int h)
{
    static const int tail[8] = {26, 4, 34, 12, 0, 22, 8, 30};

    round_rect(x, y, w - 36, h, 8, CREAM, 255);
    for (int yy = 0; yy < h; yy++)
        rect(x + w - 44, y + yy, 8 + tail[(yy / 3) % 8], 1, CREAM, 255);
}

static const FontGlyph *find_glyph(const FontFace *f, uint32_t code)
{
    for (unsigned i = 0; i < f->count; i++)
        if (f->glyphs[i].code == code) return &f->glyphs[i];
    return &f->glyphs[0];
}

int text_width(const FontFace *f, const char *s)
{
    int w = 0;

    for (; *s; s++) w += find_glyph(f, (uint8_t)*s)->advance;
    return w;
}

/* Texto em Latin-1; max_w corta com reticências implícitas (sem transbordar). */
void text(const FontFace *f, int x, int y, const char *s, Rgb c, int max_w)
{
    int start = x;

    for (; *s; s++) {
        const FontGlyph *g = find_glyph(f, (uint8_t)*s);
        if (max_w > 0 && x + g->advance > start + max_w) break;
        for (int yy = 0; yy < g->h; yy++)
            for (int xx = 0; xx < g->w; xx++)
                pixel(x + g->x + xx, y + g->y + yy, c,
                      f->alpha[g->offset + (uint32_t)(yy * g->w + xx)]);
        x += g->advance;
    }
}

void centered(const FontFace *f, int cx, int cy, const char *s, Rgb c)
{
    text(f, cx - text_width(f, s) / 2, cy - f->line / 2, s, c, 0);
}

int hint(int x, int y, const char *button, const char *label)
{
    disc(x + 17, y + 17, 17, WHITE, 255);
    centered(&FONT_SMALL, x + 17, y + 17, button, INK);
    text(&FONT_SMALL, x + 44, y + 17 - FONT_SMALL.line / 2, label, WHITE, 0);
    return x + 44 + text_width(&FONT_SMALL, label) + 28;
}

/* Medalhão com a inicial: substitui ícones enquanto a arte não é extraída. */
void medal(int cx, int cy, int r, Rgb color, const char *label,
                  const FontFace *f)
{
    char initial[2] = { label[0], 0 };

    disc(cx, cy, r + 3, CREAM, 255);
    disc(cx, cy, r, color, 255);
    centered(f, cx, cy, initial, WHITE);
}

void icon(const PlatIcon *art, int cx, int cy, int scale)
{
    int half = PLAT_ICON_SIZE * scale / 2;

    if (!art) return;
    for (int y = 0; y < PLAT_ICON_SIZE * scale; y++) {
        for (int x = 0; x < PLAT_ICON_SIZE * scale; x++) {
            const uint8_t *p = art->rgba +
                (y / scale * PLAT_ICON_SIZE + x / scale) * 4;
            if (p[3])
                pixel(cx - half + x, cy - half + y, (Rgb){p[0], p[1], p[2]}, 255);
        }
    }
}
