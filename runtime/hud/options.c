/* Tela de opções, pensada para teclado, controle e mouse. */
#include "kit.h"

static void tabs_bar(const PlatOptionsView *v)
{
    static const char *const names[] = {"Game", "Video", "Comfort", "Controls"};

    for (unsigned i = 0; i < v->tab_count; i++) {
        int x = PLAT_OPT_TAB_X + (int)i * PLAT_OPT_TAB_W, on = i == v->tab;

        plate(x, PLAT_OPT_TAB_Y, PLAT_OPT_TAB_W - 10, PLAT_OPT_TAB_H, 14,
              on ? WHITE : SLATE, on ? PLATINUM : CHARCOAL, 255);
        if (on) rect(x + 14, PLAT_OPT_TAB_Y + PLAT_OPT_TAB_H + 3,
                     PLAT_OPT_TAB_W - 38, 4, GOLD, 255);
        centered(&FONT_BODY, x + (PLAT_OPT_TAB_W - 10) / 2,
                 PLAT_OPT_TAB_Y + PLAT_OPT_TAB_H / 2, names[v->tabs[i]], on ? INK : WHITE);
    }
}

static void arrow(int cx, int cy, int dir, Rgb c)
{
    for (int i = 0; i < 9; i++)
        rect(cx + dir * (4 - i), cy - i, 2, 2 * i + 1, c, 255);
}

/* Quebra o texto de ajuda em linhas que cabem na largura. */
static void paragraph(int x, int y, const char *s, int width)
{
    char line[128] = "";

    while (*s) {
        char word[48], joined[180];
        size_t n = strcspn(s, " ");

        snprintf(word, sizeof word, "%.*s", (int)n, s);
        s += n + (s[n] == ' ');
        snprintf(joined, sizeof joined, "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && text_width(&FONT_BODY, joined) > width) {
            text(&FONT_BODY, x, y, line, WHITE, 0);
            y += FONT_BODY.line + 6;
            snprintf(line, sizeof line, "%s", word);
        } else {
            snprintf(line, sizeof line, "%.127s", joined);
        }
    }
    text(&FONT_BODY, x, y, line, WHITE, 0);
}

static void controls(const PlatOptionsView *v)
{
    panel(PLAT_OPT_ROW_X, PLAT_OPT_ROW_Y, 1180, 482, 238);
    text(&FONT_SMALL, 390, PLAT_OPT_ROW_Y + 20, "KEYBOARD", GOLD, 0);
    text(&FONT_SMALL, 790, PLAT_OPT_ROW_Y + 20, "GAMEPAD", GOLD, 0);

    for (unsigned i = 0; i < PLAT_OPT_CONTROL_ROWS; i++) {
        int y = PLAT_OPT_ROW_Y + 62 + (int)i * 31;
        int selected = i == v->row;
        int keyboard_on = selected && v->control_device == 0u;
        int gamepad_on = selected && v->control_device == 1u;

        rect(80, y - 5, 1120, 1, SLATE, 255);
        if (selected)
            rect(82, y - 3, 1116, 26, (Rgb){49, 66, 88}, 255);

        text(&FONT_BODY, 90, y + 2, v->control_labels[i],
             selected ? GOLD : MUTED, 0);

        if (keyboard_on)
            brush(315, y - 5, 300, 26);
        else
            plate(315, y - 5, 300, 26, 7, SLATE, CHARCOAL, 240);
        centered(&FONT_BODY, 465, y + 8, 
                 v->control_capture && keyboard_on ? "Press a key..." :
                 v->control_keyboard[i], keyboard_on ? INK : WHITE);

        if (gamepad_on)
            brush(705, y - 5, 300, 26);
        else
            plate(705, y - 5, 300, 26, 7, SLATE, CHARCOAL, 240);
        centered(&FONT_BODY, 855, y + 8,
                 v->control_capture && gamepad_on ? "Press a button..." :
                 v->control_gamepad[i], gamepad_on ? INK : WHITE);
    }

    rect(80, 596, 1120, 1, SLATE, 255);
    if (v->control_capture) {
        text(&FONT_BODY, 90, 610, v->control_status, GOLD, 0);
        text(&FONT_SMALL, 90, 632, "Press ESC to cancel.", MUTED, 0);
    } else {
        text(&FONT_SMALL, 90, 610,
             "UP / DOWN: select action   LEFT / RIGHT: choose device   A: remap",
             WHITE, 0);
        text(&FONT_SMALL, 90, 632, v->control_status, MUTED, 0);
    }
}

void recipe_options(const PlatOptionsView *v)
{
    int hx;

    backdrop();
    heading(50, 16, "Options", 1180);
    plate(PLAT_OPT_CLOSE_X, PLAT_OPT_CLOSE_Y, PLAT_OPT_CLOSE_W, PLAT_OPT_CLOSE_H, 12,
          SLATE, CHARCOAL, 255);
    centered(&FONT_BODY, PLAT_OPT_CLOSE_X + PLAT_OPT_CLOSE_W / 2,
             PLAT_OPT_CLOSE_Y + PLAT_OPT_CLOSE_H / 2, "Done", WHITE);
    tabs_bar(v);
    if ((v->tabs[v->tab] != PLAT_TAB_CONTROLS) && v->row_count <= 6u)
        mascots(70, 580, 88, 235);

    if (v->tabs[v->tab] == PLAT_TAB_CONTROLS) {
        controls(v);
    } else {
        for (unsigned i = 0; i < v->row_count; i++) {
            int y = PLAT_OPT_ROW_Y + (int)i * PLAT_OPT_ROW_H, on = i == v->row;
            int mid = y + (PLAT_OPT_ROW_H - 6) / 2;
            Rgb c = on ? INK : WHITE;

            if (on) brush(PLAT_OPT_ROW_X, y, PLAT_OPT_ROW_W, PLAT_OPT_ROW_H - 6);
            else plate(PLAT_OPT_ROW_X, y, PLAT_OPT_ROW_W, PLAT_OPT_ROW_H - 6, 14,
                       CHARCOAL, INK, 225);
            text(&FONT_BODY, PLAT_OPT_ROW_X + 36, mid - FONT_BODY.line / 2,
                 v->labels[i], c, 0);
            arrow(PLAT_OPT_LEFT_X + 30, mid, -1, on ? CRIMSON : PLATINUM);
            centered(&FONT_BODY, PLAT_OPT_LEFT_X + 160, mid, v->values[i], c);
            arrow(PLAT_OPT_LEFT_X + 290, mid, 1, on ? CRIMSON : PLATINUM);
        }
        panel(880, PLAT_OPT_ROW_Y, 350, 354, 238);
        if (v->row < v->row_count) {
            text(&FONT_BODY, 910, PLAT_OPT_ROW_Y + 26, v->labels[v->row], GOLD, 300);
            rect(910, PLAT_OPT_ROW_Y + 66, 290, 2, SLATE, 255);
            if (v->help) paragraph(910, PLAT_OPT_ROW_Y + 86, v->help, 295);
        }
    }

    footer();
    hx = hint(50, H - 48, "L", "");
    hx = hint(hx - 20, H - 48, "R", "Tab");
    hx = hint(hx, H - 48, "A",
              v->tabs[v->tab] == PLAT_TAB_CONTROLS ? "Rebind" : "Change");
    hint(hx, H - 48, "B", "Save and close");
}
