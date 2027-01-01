#include "kit.h"

static const char *const POCKET_NAMES[8] = {
    "Items", "Medicine", "Pok\xe9 Balls", "TMs & HMs",
    "Berries", "Mail", "Battle Items", "Key Items"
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

void recipe_bag(const PlatView *v, const uint8_t *top, unsigned scale)
{
    unsigned pocket = v->pocket & 7u;
    int tab_w = v->pocket_count ? 1180 / (int)v->pocket_count : 0;
    int row_h = v->count > 8u ? 500 / (int)v->count : 62;
    char label[64], amount[16];
    int hx;

    backdrop();
    heading(50, 16, "Bag", 1180);
    text(&FONT_BODY, 170, 30, POCKET_NAMES[pocket], GOLD, 0);

    for (unsigned i = 0; i < v->pocket_count; i++) {
        unsigned type = v->pockets[i] & 7u;
        int tx = 50 + (int)i * tab_w;
        int on = type == v->pocket;

        plate(tx, 92, tab_w - 8, 44, 12, on ? WHITE : SLATE,
              on ? PLATINUM : CHARCOAL, 255);
        if (on) rect(tx + 12, 138, tab_w - 32, 4, GOLD, 255);
        centered(&FONT_SMALL, tx + (tab_w - 8) / 2, 114, POCKET_NAMES[type],
                 on ? INK : WHITE);
    }

    for (unsigned i = 0; i < v->count; i++) {
        int y = 160 + (int)i * row_h;
        int selected = i == v->cursor && !v->headers[i];

        if (y + row_h > 660) break;
        if (selected) brush(50, y + 2, 650, row_h - 4);
        else if (!v->headers[i]) rect(62, y + row_h - 2, 600, 1, SLATE, 180);
        item_label(v, i, label, sizeof label);
        if (v->icon_member[i])
            icon(plat_assets_item_icon(v->icon_member[i], v->palette_member[i]),
                 92, y + row_h / 2, row_h >= 60 ? 2 : 1);
        text(&FONT_BODY, 128, y + row_h / 2 - FONT_BODY.line / 2, label,
             v->headers[i] ? GOLD : selected ? INK : WHITE, 450);
        if (shows_quantity(v, i)) {
            snprintf(amount, sizeof amount, "\xd7%u", v->quantities[i]);
            text(&FONT_BODY, 646 - text_width(&FONT_BODY, amount),
                 y + row_h / 2 - FONT_BODY.line / 2, amount,
                 selected ? INK : MUTED, 0);
        }
    }

    panel(730, 160, 500, 492, 235);
    if (v->cursor < v->count && !v->headers[v->cursor]) {
        diamond(980, 260, 88, PLATINUM, 255);
        diamond(980, 260, 85, CHARCOAL, 255);
        if (v->icon_member[v->cursor])
            icon(plat_assets_item_icon(v->icon_member[v->cursor],
                                       v->palette_member[v->cursor]), 980, 260, 4);
        else
            icon(plat_assets_menu_icon(2u, 1), 980, 260, 4);   /* fechar */
        centered(&FONT_TITLE, 980, 372, v->labels[v->cursor], WHITE);
        if (shows_quantity(v, v->cursor)) {
            snprintf(amount, sizeof amount, "In bag: %u", v->quantities[v->cursor]);
            centered(&FONT_BODY, 980, 420, amount, GOLD);
        }
    }
    /*
     * A descrição vem da própria tela do jogo (faixa y 144..191, à direita do
     * botão antigo). Só as letras, que são claras, passam para o painel novo.
     */
    if (top) {
        int s = scale == 2u ? 2 : 1;
        for (int y = 0; y < 96; y++) {
            const uint8_t *src = top + (size_t)((144 + y / 2) * s) * 256u * (size_t)s * 4u;
            for (int x = 0; x < 432; x++) {
                const uint8_t *p = src + (size_t)((40 + x / 2) * s) * 4u;
                if (p[0] > 224 && p[1] > 224 && p[2] > 224)
                    pixel(764 + x, 540 + y, WHITE, 255);
            }
        }
    }
    footer();
    hx = hint(50, H - 48, "L", "");
    hx = hint(hx - 20, H - 48, "R", "Pocket");
    hx = hint(hx, H - 48, "A", "Select");
    hint(hx, H - 48, "B", "Back");
}
