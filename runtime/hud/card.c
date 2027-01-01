/* Ficha do treinador. */
#include "kit.h"

static void art(const uint8_t *rgba, int w, int h, int x0, int y0, int zoom,
                int lit)
{
    for (int y = 0; y < h * zoom; y++) {
        for (int x = 0; x < w * zoom; x++) {
            const uint8_t *p = rgba + (size_t)(y / zoom * w + x / zoom) * 4u;
            Rgb c = {p[0], p[1], p[2]};
            if (!p[3]) continue;
            if (!lit) {                         /* insígnia ainda não obtida */
                uint8_t g = (uint8_t)((p[0] * 3 + p[1] * 6 + p[2]) / 20 + 30);
                c = (Rgb){g, g, (uint8_t)(g + 14)};
            }
            pixel(x0 + x, y0 + y, c, 255);
        }
    }
}

static void line(int y, const char *label, const char *value)
{
    rect(80, y + 36, 720, 1, SLATE, 255);
    text(&FONT_BODY, 90, y, label, MUTED, 0);
    text(&FONT_BODY, 790 - text_width(&FONT_BODY, value), y, value, WHITE, 0);
}

static void date(char *out, size_t size, unsigned y, unsigned m, unsigned d)
{
    static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

    if (m < 1u || m > 12u || !d) snprintf(out, size, "---");
    else snprintf(out, size, "%s %u, %u", months[m - 1u], d, 2000u + y);
}

void recipe_card(const PlatCard *c)
{
    static const char *const badges[8] = {
        "Coal", "Forest", "Cobble", "Fen", "Relic", "Mine", "Icicle", "Beacon"
    };
    Rgb accent = c->female ? (Rgb){196, 66, 112} : (Rgb){52, 102, 184},
        deep = c->female ? (Rgb){104, 30, 66} : (Rgb){26, 48, 100};
    char value[48];
    unsigned owned = 0;

    backdrop();
    heading(50, 16, "Trainer Card", 1180);
    snprintf(value, sizeof value, "ID No. %05u", c->id);
    text(&FONT_BODY, 1230 - text_width(&FONT_BODY, value), 34, value, GOLD, 0);

    /* dados */
    panel(50, 92, 780, 384, 245);
    plate(52, 94, 776, 66, 21, accent, deep, 255);
    text(&FONT_TITLE, 90, 127 - FONT_TITLE.line / 2, c->name, WHITE, 0);
    for (unsigned i = 0; i < 5u; i++)
        diamond(680 + (int)i * 28, 127, 10, i < c->stars ? GOLD : SLATE, 255);
    snprintf(value, sizeof value, "$%u", c->money);
    line(178, "Money", value);
    if (c->pokedex) snprintf(value, sizeof value, "%u seen", c->seen);
    else snprintf(value, sizeof value, "---");
    line(220, "Pok\xe9" "dex", value);
    snprintf(value, sizeof value, "%u", c->score);
    line(262, "Score", value);
    snprintf(value, sizeof value, "%u:%02u", c->hours, c->minutes);
    line(304, "Play Time", value);
    date(value, sizeof value, c->started_year, c->started_month, c->started_day);
    line(346, "Adventure Started", value);
    date(value, sizeof value, c->hof_year, c->hof_month, c->hof_day);
    line(388, "Hall of Fame Debut", value);
    snprintf(value, sizeof value, "%u W  %u L  /  %u trades",
             c->link_wins, c->link_losses, c->trades);
    line(430, "Link Record", value);

    /* retrato */
    panel(860, 92, 370, 384, 245);
    plate(862, 94, 366, 380, 21, deep, INK, 255);
    diamond(1045, 300, 150, accent, 90);
    if (c->have_art)
        art(c->portrait, PLAT_PORTRAIT_W, PLAT_PORTRAIT_H, 1045 - 160, 130, 5, 1);

    /* insígnias, com os retratos dos líderes */
    panel(50, 494, 1180, 152, 245);
    for (unsigned i = 0; i < 8u; i++) owned += c->badge[i];
    snprintf(value, sizeof value, "BADGES  %u/8", owned);
    text(&FONT_SMALL, 80, 506, value, GOLD, 0);
    for (unsigned i = 0; i < 8u; i++) {
        int x = 100 + (int)i * 141;

        plate(x - 3, 533, 86, 86, 12, c->badge[i] ? GOLD : SLATE,
              c->badge[i] ? CRIMSON : CHARCOAL, 255);
        if (c->have_art)
            art(c->leaders + (size_t)i * PLAT_LEADER * PLAT_LEADER * 4u,
                PLAT_LEADER, PLAT_LEADER, x, 536, 2, c->badge[i]);
        centered(&FONT_SMALL, x + 40, 632, badges[i], c->badge[i] ? WHITE : MUTED);
    }

    footer();
    hint(hint(50, H - 48, "B", "Back"), H - 48, "C", "Badge case");
}
