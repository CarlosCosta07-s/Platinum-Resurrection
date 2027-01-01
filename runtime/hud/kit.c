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

static unsigned noise(unsigned n)
{
    n = n * 2654435761u;
    return n >> 27;                                   /* 0..31 */
}

/* Placa de cantos suaves com degradê vertical. */
void plate(int x, int y, int w, int h, int cut, Rgb top, Rgb bottom, unsigned a)
{
    int r = cut * 2 / 3;

    if (r > h / 2) r = h / 2;
    for (int yy = 0; yy < h; yy++) {
        Rgb c = mix(top, bottom, yy, h - 1);
        int dy = yy < r ? r - yy : yy >= h - r ? yy - (h - r - 1) : 0;
        int in = 0;

        while (in < r && (r - in) * (r - in) + dy * dy > r * r + r) in++;
        rect(x + in, y + yy, w - 2 * in, 1, c, a);
    }
}

/* Painel escuro translúcido com filete creme, como nos menus de Arceus. */
void panel(int x, int y, int w, int h, unsigned a)
{
    int r = h > 90 ? 18 : 12;

    round_rect(x + 4, y + 6, w, h, r, INK, a / 3u);
    round_rect(x, y, w, h, r, (Rgb){30, 34, 54}, a * 15u / 16u);
    rect(x + r, y + 5, w - 2 * r, 1, CREAM, 120);
    rect(x + r, y + h - 6, w - 2 * r, 1, CREAM, 60);
}

/* Seleção em pincelada creme: bordas irregulares e cerdas secas nas pontas. */
void brush(int x, int y, int w, int h)
{
    for (int yy = 0; yy < h; yy++) {
        unsigned seed = (unsigned)(yy / 2 + h * 7);
        int edge = yy < h - 1 - yy ? yy : h - 1 - yy;     /* distância da borda */
        int left = (int)noise(seed) / 4 + (edge < 6 ? (6 - edge) * 2 : 0);
        int right = w - (int)noise(seed + 101u) / 2 - (edge < 6 ? (6 - edge) * 3 : 0);
        unsigned a = edge == 0 ? 150u : 255u;

        rect(x + left, y + yy, right - left, 1, CREAM, a);
        if (noise(seed + 57u) > 12u) {                 /* fios soltos */
            int tail = 8 + (int)noise(seed + 13u);
            rect(x + right + 3, y + yy, tail, 1, CREAM, 170);
        }
        if (noise(seed + 211u) > 22u)
            rect(x + left - 9, y + yy, 6, 1, CREAM, 150);
    }
}

void diamond(int cx, int cy, int r, Rgb c, unsigned a)
{
    for (int y = -r; y <= r; y++) {
        int half = r - (y < 0 ? -y : y);
        rect(cx - half, cy + y, half * 2 + 1, 1, c, a);
    }
}

const unsigned kit_mascot_species[KIT_MASCOTS] = {
    387, 390, 393, 403, 25, 448, 483, 487, 484
};
static uint8_t mascot_palette[KIT_MASCOTS];
static unsigned ball_member, ball_colors;

void kit_backdrop_art(const uint8_t palettes[KIT_MASCOTS],
                      unsigned ball_icon, unsigned ball_palette)
{
    memcpy(mascot_palette, palettes, KIT_MASCOTS);
    ball_member = ball_icon;
    ball_colors = ball_palette;
}

static const PlatIcon *ball_art(void)
{
    return ball_member ? plat_assets_item_icon(ball_member, ball_colors) : NULL;
}

/* Ícone original da Poké Ball como marca d'água: pixels nítidos, como na
 * arte, em tom único. Contorno e faixa ficam vazados para ela ser lida. */
void ball_mark(int cx, int cy, int size, unsigned alpha)
{
    const PlatIcon *art = ball_art();
    int x0 = 32, y0 = 32, x1 = -1, y1 = -1, k;

    if (!art) return;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            if (art->rgba[(y * 32 + x) * 4 + 3]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (x1 < x0) return;
    k = size / (x1 - x0 + 1);
    if (k < 1) k = 1;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const uint8_t *p = art->rgba + (y * 32 + x) * 4;

            if (!p[3] || (p[0] * 3 + p[1] * 6 + p[2]) / 10 < 100) continue;
            /* metade colorida em meio tom, metade branca cheia */
            rect(cx + (2 * (x - x0) - (x1 - x0 + 1)) * k / 2,
                 cy + (2 * (y - y0) - (y1 - y0 + 1)) * k / 2, k, k, CREAM,
                 p[0] - p[2] > 80 ? alpha * 3 / 5 : alpha);
        }
    }
}

void mascots(int x, int y, int step, unsigned alpha)
{
    for (int i = 0; i < KIT_MASCOTS; i++) {
        const PlatIcon *art = plat_assets_pokemon_icon(kit_mascot_species[i],
                                                       mascot_palette[i]);
        if (!art) continue;
        for (int yy = 0; yy < 64; yy++)
            for (int xx = 0; xx < 64; xx++) {
                const uint8_t *p = art->rgba + (yy / 2 * 32 + xx / 2) * 4;
                if (p[3])
                    pixel(x + i * step + xx, y + yy, (Rgb){p[0], p[1], p[2]}, alpha);
            }
    }
}

void backdrop(void)
{
    for (int y = 0; y < H; y++)
        rect(0, y, W, 1, mix((Rgb){46, 66, 104}, (Rgb){18, 20, 34}, y, H - 1), 255);
    ball_mark(1100, 585, 144, 34);
}

void heading(int x, int y, const char *title, int rule_w)
{
    const PlatIcon *ball = ball_art();

    if (ball) icon(ball, x + 14, y + FONT_TITLE.line / 2, 2);
    else diamond(x + 10, y + FONT_TITLE.line / 2, 11, GOLD, 255);
    text(&FONT_TITLE, x + 46, y, title, CREAM, 0);
    rect(x, y + FONT_TITLE.line + 8, rule_w, 1, CREAM, 150);
    rect(x, y + FONT_TITLE.line + 7, 96, 3, GOLD, 255);
}

void footer(void)
{
    rect(0, H - 60, W, 60, INK, 220);
    rect(0, H - 60, W, 1, CREAM, 110);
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
