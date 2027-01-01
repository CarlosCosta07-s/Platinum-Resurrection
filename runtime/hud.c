/*
 * Sistema visual: painéis de carvão translúcido, seleção em faixa creme com a
 * ponta "pincelada" e botões redondos. Desenho original, inspirado no estilo
 * de RPGs modernos; nenhum recurso gráfico vem de outro jogo.
 */
#include "hud.h"

#include <stdio.h>
#include <string.h>

#include "font_data.h"
#include "save_compat.h"
#include "save_store.h"

#define W PLAT_UI_SINGLE_WIDTH
#define H PLAT_UI_SINGLE_HEIGHT

typedef struct { uint8_t r, g, b; } Rgb;

static const Rgb INK = {33, 34, 38}, CHARCOAL = {28, 31, 37},
                 SLATE = {58, 63, 72}, CREAM = {238, 232, 210},
                 WHITE = {246, 246, 242}, MUTED = {166, 170, 176},
                 GOLD = {214, 180, 98};

static uint8_t *cv;

static void pixel(int x, int y, Rgb c, unsigned a)
{
    uint8_t *p;

    if (x < 0 || y < 0 || x >= W || y >= H || a == 0u) return;
    p = cv + ((size_t)y * W + (size_t)x) * 4u;
    p[0] = (uint8_t)((c.r * a + p[0] * (255u - a)) / 255u);
    p[1] = (uint8_t)((c.g * a + p[1] * (255u - a)) / 255u);
    p[2] = (uint8_t)((c.b * a + p[2] * (255u - a)) / 255u);
    p[3] = 255;
}

static void rect(int x, int y, int w, int h, Rgb c, unsigned a)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) pixel(xx, yy, c, a);
}

static void round_rect(int x, int y, int w, int h, int r, Rgb c, unsigned a)
{
    for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
            int dx = xx < r ? r - xx : xx >= w - r ? xx - (w - r - 1) : 0;
            int dy = yy < r ? r - yy : yy >= h - r ? yy - (h - r - 1) : 0;
            if (dx * dx + dy * dy <= r * r) pixel(x + xx, y + yy, c, a);
        }
    }
}

static void disc(int cx, int cy, int r, Rgb c, unsigned a)
{
    round_rect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, c, a);
}

/* Faixa de seleção com a ponta direita irregular. */
static void brush(int x, int y, int w, int h)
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

static int text_width(const FontFace *f, const char *s)
{
    int w = 0;

    for (; *s; s++) w += find_glyph(f, (uint8_t)*s)->advance;
    return w;
}

/* Texto em Latin-1; max_w corta com reticências implícitas (sem transbordar). */
static void text(const FontFace *f, int x, int y, const char *s, Rgb c, int max_w)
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

static void centered(const FontFace *f, int cx, int cy, const char *s, Rgb c)
{
    text(f, cx - text_width(f, s) / 2, cy - f->line / 2, s, c, 0);
}

static int hint(int x, int y, const char *button, const char *label)
{
    disc(x + 17, y + 17, 17, WHITE, 255);
    centered(&FONT_SMALL, x + 17, y + 17, button, INK);
    text(&FONT_SMALL, x + 44, y + 17 - FONT_SMALL.line / 2, label, WHITE, 0);
    return x + 44 + text_width(&FONT_SMALL, label) + 28;
}

/* Medalhão com a inicial: substitui ícones enquanto a arte não é extraída. */
static void medal(int cx, int cy, int r, Rgb color, const char *label,
                  const FontFace *f)
{
    char initial[2] = { label[0], 0 };

    disc(cx, cy, r + 3, CREAM, 255);
    disc(cx, cy, r, color, 255);
    centered(f, cx, cy, initial, WHITE);
}

static const Rgb OPTION_COLORS[9] = {
    {181, 84, 76}, {74, 125, 170}, {172, 132, 72}, {110, 108, 160},
    {84, 140, 108}, {112, 120, 134}, {96, 96, 100}, {70, 140, 150},
    {150, 90, 90}
};

static void draw_save_slots(void)
{
    const int x = 340, y = 96;
    unsigned active = save_compat_active_slot();

    round_rect(x, y, 420, 440, 18, CHARCOAL, 228);
    text(&FONT_TITLE, x + 28, y + 16, "Save data", WHITE, 0);
    for (unsigned i = 0; i <= SAVE_STORE_MANUAL_SLOT_COUNT; i++) {
        SaveStoreSlot slot = i < SAVE_STORE_MANUAL_SLOT_COUNT
                             ? (SaveStoreSlot)i : SAVE_STORE_AUTOSAVE;
        SaveStoreInfo info;
        SaveStoreResult r = save_store_get_info(slot, &info);
        const char *status = r == SAVE_STORE_EMPTY ? "Empty"
                           : r == SAVE_STORE_CORRUPT ? "Corrupt"
                           : r != SAVE_STORE_OK ? "Read error"
                           : info.payload_size != SAVE_COMPAT_FLASH_SIZE ? "Unsupported"
                           : info.recovered_from_backup ? "Recoverable" : "Saved data";
        int row = y + 84 + (int)i * 62;
        int is_active = active == i + 1u;
        char name[16];

        if (i < SAVE_STORE_MANUAL_SLOT_COUNT)
            snprintf(name, sizeof name, "Slot %u", i + 1u);
        else
            snprintf(name, sizeof name, "Autosave");
        if (is_active) round_rect(x + 16, row, 388, 52, 10, CREAM, 255);
        else round_rect(x + 16, row, 388, 52, 10, SLATE, 200);
        text(&FONT_BODY, x + 34, row + 26 - FONT_BODY.line / 2, name,
             is_active ? INK : WHITE, 0);
        text(&FONT_SMALL, x + 386 - text_width(&FONT_SMALL, status),
             row + 26 - FONT_SMALL.line / 2, status, is_active ? INK : MUTED, 0);
    }
}

static void draw_pause(const PlatView *v)
{
    const int x = 752;
    int hx;

    rect(0, 0, W, H, (Rgb){0, 0, 0}, 80);   /* o mundo recua atrás do menu */
    /* Borda esquerda inclinada; cobre a janela original (x >= 800). */
    for (int y = 0; y < H; y++)
        rect(x + (H - y) / 28, y, W - x, 1, CHARCOAL, 255);
    text(&FONT_TITLE, x + 66, 30, "Menu", WHITE, 0);
    rect(x + 66, 92, 80, 4, GOLD, 255);
    for (unsigned i = 0; i < v->count; i++) {
        int y = 118 + (int)i * 70;
        int selected = i == v->cursor;

        if (selected) brush(x + 48, y, 448, 60);
        medal(x + 90, y + 30, 21, OPTION_COLORS[v->options[i] % 9u],
              v->labels[i], &FONT_BODY);
        text(&FONT_BODY, x + 132, y + 30 - FONT_BODY.line / 2, v->labels[i],
             selected ? INK : WHITE, 330);
    }
    hx = hint(x + 56, H - 56, "A", "Confirm");
    hint(hx, H - 56, "B", "Back");
    if (v->cursor < v->count && v->options[v->cursor] == 4u) draw_save_slots();
}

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
static void draw_box_menu(const PlatView *v, const PlatLayout *l)
{
    int ox, oy, ow, oh, x, y, w, h, right, low;
    unsigned columns = v->kind == PLAT_VIEW_CHOICE && v->columns ? v->columns : 1u;
    unsigned rows = v->kind == PLAT_VIEW_CHOICE && v->rows ? v->rows : v->count;
    int cell_w = 320, row_h;

    if (rows == 0u) return;
    map_window(v, l, &ox, &oy, &ow, &oh);
    for (unsigned i = 0; i < v->count; i++) {
        int need = text_width(&FONT_BODY, v->labels[i]) + 100;
        if (need > cell_w) cell_w = need;
    }
    w = cell_w * (int)columns + 24;
    if (w < ow + 32) w = ow + 32;
    row_h = 58;
    if ((int)rows * row_h + 24 > H - 40) row_h = (H - 64) / (int)rows;
    h = (int)rows * row_h + 24;
    if (h < oh + 32) h = oh + 32;
    right = ox + ow + 16;
    low = oy + oh + 16;
    x = right - w;
    y = low - h;
    if (x < 8) x = 8;
    if (y < 8) y = 8;
    if (x + w > W - 8) x = W - 8 - w;
    if (y + h > H - 8) y = H - 8 - h;

    round_rect(x, y, w, h, 18, CHARCOAL, 255);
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

static const char *const POCKET_NAMES[8] = {
    "Items", "Medicine", "Pok\xe9 Balls", "TMs & HMs",
    "Berries", "Mail", "Battle Items", "Key Items"
};
static const Rgb POCKET_COLORS[8] = {
    {84, 130, 170}, {176, 88, 120}, {181, 84, 76}, {120, 104, 170},
    {90, 142, 92}, {164, 140, 90}, {190, 124, 66}, {100, 116, 128}
};

static void item_label(const PlatView *v, unsigned i, char *out, size_t size)
{
    unsigned id = v->item_ids[i];

    if (v->has_item[i] && v->pocket == 3u && id >= 328u && id <= 427u)
        snprintf(out, size, "%s%02u  %s", id >= 420u ? "HM" : "TM",
                 id >= 420u ? id - 419u : id - 327u, v->labels[i]);
    else
        snprintf(out, size, "%s", v->labels[i]);
}

/* HMs e itens-chave não têm quantidade. */
static int shows_quantity(const PlatView *v, unsigned i)
{
    return v->has_item[i] && v->pocket != 7u &&
           !(v->pocket == 3u && v->item_ids[i] >= 420u && v->item_ids[i] <= 427u);
}

static void draw_bag(const PlatView *v, const uint8_t *top, unsigned scale)
{
    unsigned pocket = v->pocket & 7u;
    int tab_w = v->pocket_count ? 1180 / (int)v->pocket_count : 0;
    int row_h = v->count > 8u ? 500 / (int)v->count : 62;
    char label[64], amount[16];
    int hx;

    rect(0, 0, W, H, CHARCOAL, 255);
    text(&FONT_TITLE, 50, 20, "Bag", WHITE, 0);
    text(&FONT_BODY, 160, 34, POCKET_NAMES[pocket], GOLD, 0);

    for (unsigned i = 0; i < v->pocket_count; i++) {
        unsigned type = v->pockets[i] & 7u;
        int tx = 50 + (int)i * tab_w;
        int on = type == v->pocket;

        round_rect(tx, 92, tab_w - 8, 44, 22, on ? CREAM : SLATE, 255);
        centered(&FONT_SMALL, tx + (tab_w - 8) / 2, 114, POCKET_NAMES[type],
                 on ? INK : WHITE);
    }

    for (unsigned i = 0; i < v->count; i++) {
        int y = 160 + (int)i * row_h;
        int selected = i == v->cursor && !v->headers[i];

        if (y + row_h > 660) break;
        if (selected) brush(50, y + 2, 650, row_h - 4);
        else if (!v->headers[i]) rect(62, y + row_h - 2, 600, 1, SLATE, 255);
        item_label(v, i, label, sizeof label);
        if (!v->headers[i])
            medal(92, y + row_h / 2, row_h / 3, POCKET_COLORS[pocket],
                  v->labels[i], &FONT_SMALL);
        text(&FONT_BODY, 128, y + row_h / 2 - FONT_BODY.line / 2, label,
             v->headers[i] ? GOLD : selected ? INK : WHITE, 450);
        if (shows_quantity(v, i)) {
            snprintf(amount, sizeof amount, "\xd7%u", v->quantities[i]);
            text(&FONT_BODY, 646 - text_width(&FONT_BODY, amount),
                 y + row_h / 2 - FONT_BODY.line / 2, amount,
                 selected ? INK : MUTED, 0);
        }
    }

    round_rect(730, 160, 500, 500, 24, SLATE, 150);
    if (v->cursor < v->count && !v->headers[v->cursor]) {
        medal(980, 260, 62, POCKET_COLORS[pocket], v->labels[v->cursor], &FONT_TITLE);
        centered(&FONT_TITLE, 980, 372, v->labels[v->cursor], WHITE);
        if (shows_quantity(v, v->cursor)) {
            snprintf(amount, sizeof amount, "In bag: %u", v->quantities[v->cursor]);
            centered(&FONT_BODY, 980, 420, amount, GOLD);
        }
    }
    /* A descrição vem da própria tela do jogo (faixa y 144..191), em 2x. */
    if (top) {
        int s = scale == 2u ? 2 : 1;
        for (int y = 0; y < 96; y++) {
            const uint8_t *src = top + (size_t)((144 + y / 2) * s) * 256u * (size_t)s * 4u;
            for (int x = 0; x < 480; x++) {
                const uint8_t *p = src + (size_t)((16 + x / 2) * s) * 4u;
                pixel(740 + x, 540 + y, (Rgb){p[0], p[1], p[2]}, 255);
            }
        }
    }
    hx = hint(50, H - 48, "L", "");
    hx = hint(hx - 20, H - 48, "R", "Pocket");
    hx = hint(hx, H - 48, "A", "Select");
    hint(hx, H - 48, "B", "Back");
}

void plat_hud_draw(uint8_t *canvas, const PlatView *view,
                   const PlatLayout *layout,
                   const uint8_t *top, unsigned source_scale)
{
    if (!canvas || !view || !layout) return;
    cv = canvas;
    switch (view->kind) {
    case PLAT_VIEW_PAUSE: draw_pause(view); break;
    case PLAT_VIEW_CHOICE:
    case PLAT_VIEW_LIST: draw_box_menu(view, layout); break;
    case PLAT_VIEW_BAG: draw_bag(view, top, source_scale); break;
    default: break;
    }
}

void plat_hud_draw_cursor(uint8_t *canvas, const PlatLayout *l,
                          unsigned x, unsigned y)
{
    int cx, cy;

    if (!canvas || !l || l->bottom_w <= 0) return;
    cv = canvas;
    cx = l->bottom_x + (int)x * l->bottom_w / 256;
    cy = l->bottom_y + (int)y * l->bottom_h / 192;
    disc(cx, cy, 15, INK, 190);
    disc(cx, cy, 11, CREAM, 255);
    disc(cx, cy, 4, GOLD, 255);
}
