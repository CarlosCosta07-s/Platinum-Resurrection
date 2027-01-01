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

/* Cantos redondos suavizados: 4 amostras só onde a borda passa. */
void round_rect(int x, int y, int w, int h, int r, Rgb c, unsigned a)
{
    for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
            unsigned in = 0;
            if ((xx >= r && xx < w - r) || (yy >= r && yy < h - r)) {
                pixel(x + xx, y + yy, c, a);
                continue;
            }
            for (int s = 0; s < 4; s++) {
                int px = xx * 4 + 1 + (s & 1) * 2, py = yy * 4 + 1 + (s >> 1) * 2;
                int dx = px < r * 4 ? r * 4 - px : px - (w - r) * 4;
                int dy = py < r * 4 ? r * 4 - py : py - (h - r) * 4;
                in += dx * dx + dy * dy <= r * r * 16;
            }
            pixel(x + xx, y + yy, c, a * in / 4u);
        }
    }
}

void disc(int cx, int cy, int r, Rgb c, unsigned a)
{
    round_rect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, c, a);
}

static Rgb mix(Rgb a, Rgb b, int t, int n)
{
    if (n <= 0) return a;
    return (Rgb){(uint8_t)(a.r + (b.r - a.r) * t / n),
                 (uint8_t)(a.g + (b.g - a.g) * t / n),
                 (uint8_t)(a.b + (b.b - a.b) * t / n)};
}

void plate(int x, int y, int w, int h, int cut, Rgb top, Rgb bottom, unsigned a)
{
    for (int yy = 0; yy < h; yy++) {
        Rgb c = mix(top, bottom, yy, h - 1);
        for (int xx = 0; xx < w; xx++) {
            int tl = xx + yy - cut, br = (w - 1 - xx) + (h - 1 - yy) - cut;
            int d = tl < br ? tl : br;
            if (d >= 0) pixel(x + xx, y + yy, c, d == 0 ? a / 2u : a);
        }
    }
}

void panel(int x, int y, int w, int h, unsigned a)
{
    int cut = h > 90 ? 22 : h / 4;

    plate(x + 6, y + 8, w, h, cut, INK, INK, a * 2u / 5u);
    plate(x, y, w, h, cut, PLATINUM, SLATE, a);
    plate(x + 2, y + 2, w - 4, h - 4, cut - 1, CHARCOAL, INK, a);
    rect(x + cut + 6, y + 6, w / 3, 2, GOLD, a * 3u / 4u);
}

void brush(int x, int y, int w, int h)
{
    int cut = h / 3;

    plate(x, y, w, h, cut, WHITE, PLATINUM, 255);
    plate(x + 10, y + 8, 6, h - 16, 2, GOLD, GOLD, 255);
    for (int yy = 0; yy < h; yy++) {
        int edge = x + w - 34 + (h - yy) * 14 / h;
        int right = x + w - ((h - 1 - yy) < cut ? cut - (h - 1 - yy) : 0);
        rect(edge, y + yy, 7, 1, GOLD, 255);
        if (right > edge + 12) rect(edge + 12, y + yy, right - edge - 12, 1, CRIMSON, 255);
    }
}

void diamond(int cx, int cy, int r, Rgb c, unsigned a)
{
    for (int y = -r; y <= r; y++) {
        int half = r - (y < 0 ? -y : y);
        rect(cx - half, cy + y, half * 2 + 1, 1, c, a);
    }
}

/* Triângulo fino e inclinado, usado como estilhaço no fundo. */
static void shard(int x, int y, int w, int h, int lean, Rgb c, unsigned a)
{
    for (int yy = 0; yy < h; yy++) {
        int span = w * (h - yy) / h;
        rect(x + lean * yy / h, y + yy, span, 1, c, a);
    }
}

void backdrop(void)
{
    for (int y = 0; y < H; y++)
        rect(0, y, W, 1, mix((Rgb){34, 30, 56}, INK, y, H - 1), 255);
    shard(860, 0, 150, 620, -320, VIOLET, 70);
    shard(1090, 0, 90, 720, -260, VIOLET, 55);
    shard(1190, 120, 130, 600, -180, CRIMSON, 34);
    shard(40, 380, 70, 340, 210, VIOLET, 40);
    for (int y = 0; y < H; y++) {
        pixel(1160 - y / 2, y, GOLD, 60);
        pixel(1172 - y / 2, y, PLATINUM, 34);
    }
}

void heading(int x, int y, const char *title, int rule_w)
{
    diamond(x + 10, y + FONT_TITLE.line / 2, 11, GOLD, 255);
    text(&FONT_TITLE, x + 34, y, title, WHITE, 0);
    rect(x, y + FONT_TITLE.line + 8, rule_w, 2, PLATINUM, 190);
    rect(x, y + FONT_TITLE.line + 8, 96, 4, GOLD, 255);
}

void footer(void)
{
    rect(0, H - 60, W, 60, INK, 235);
    rect(0, H - 60, W, 2, PLATINUM, 140);
    rect(0, H - 60, 180, 2, GOLD, 255);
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
    disc(x + 17, y + 17, 17, PLATINUM, 255);
    disc(x + 17, y + 17, 15, WHITE, 255);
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
