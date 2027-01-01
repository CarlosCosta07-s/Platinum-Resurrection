#include "kit.h"
#include "save_compat.h"
#include "save_store.h"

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

void recipe_pause(const PlatView *v)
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
        {
            const PlatIcon *art = plat_assets_menu_icon(v->options[i], selected);
            disc(x + 90, y + 30, 27, selected ? CHARCOAL : SLATE, 255);
            if (art) icon(art, x + 90, y + 30, 2);
            else medal(x + 90, y + 30, 21, OPTION_COLORS[v->options[i] % 9u],
                       v->labels[i], &FONT_BODY);
        }
        text(&FONT_BODY, x + 132, y + 30 - FONT_BODY.line / 2, v->labels[i],
             selected ? INK : WHITE, 330);
    }
    hx = hint(x + 56, H - 56, "A", "Confirm");
    hint(hx, H - 56, "B", "Back");
    if (v->cursor < v->count && v->options[v->cursor] == 4u) draw_save_slots();
}
