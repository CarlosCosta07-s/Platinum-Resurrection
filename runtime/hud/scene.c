/* Tela de título e menu principal. */
#include "kit.h"

/* Logotipo original ampliado, com um halo claro para ler sobre o escuro. */
static void logo_blit(const uint8_t *logo, int x0, int y0, int scale, int halo)
{
    static uint8_t glow[PLAT_LOGO_W * PLAT_LOGO_H];

    if (!logo) return;
    if (halo) {
        for (int y = 0; y < PLAT_LOGO_H; y++) {
            for (int x = 0; x < PLAT_LOGO_W; x++) {
                int best = 0;
                for (int dy = -3; dy <= 3; dy++) {
                    for (int dx = -3; dx <= 3; dx++) {
                        int xx = x + dx, yy = y + dy, d = dx * dx + dy * dy, a;
                        if (d > 10 || xx < 0 || yy < 0 || xx >= PLAT_LOGO_W ||
                            yy >= PLAT_LOGO_H) continue;
                        a = logo[(yy * PLAT_LOGO_W + xx) * 4 + 3] *
                            (d <= 4 ? 10 : 4) / 10;
                        if (a > best) best = a;
                    }
                }
                glow[y * PLAT_LOGO_W + x] = (uint8_t)best;
            }
        }
    }
    for (int y = 0; y < PLAT_LOGO_H * scale; y++) {
        for (int x = 0; x < PLAT_LOGO_W * scale; x++) {
            int i = y / scale * PLAT_LOGO_W + x / scale;
            const uint8_t *p = logo + i * 4;
            if (halo) pixel(x0 + x, y0 + y, CREAM, glow[i] * 220u / 255u);
            pixel(x0 + x, y0 + y, (Rgb){p[0], p[1], p[2]}, p[3]);
        }
    }
}

/* Giratina em tela cheia, deslocado para a direita (o fundo é preto). */
static void backdrop_blit(const PlatScene *s, int shift, unsigned dim)
{
    int sw = 256 * (int)s->backdrop_scale, sh = 192 * (int)s->backdrop_scale;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            Rgb c = {0, 0, 0};
            if (s->backdrop && x >= shift) {
                const uint8_t *p = s->backdrop +
                    ((size_t)(y * sh / H) * (size_t)sw + (size_t)((x - shift) * sw / W)) * 4u;
                c = (Rgb){p[0], p[1], p[2]};
            }
            pixel(x, y, c, 255);
            if (dim) pixel(x, y, CHARCOAL, dim);
        }
    }
}

static void title(const PlatScene *s)
{
    backdrop_blit(s, 220, 0);
    logo_blit(s->logo, 16, 36, 3, 1);
    if (s->press_start) {
        panel(228, 566, 344, 64, 236);
        diamond(272, 599, 19, GOLD, 255);
        centered(&FONT_SMALL, 272, 598, "A", INK);
        text(&FONT_BODY, 312, 598 - FONT_BODY.line / 2, "PRESS START", WHITE, 0);
        diamond(548, 599, 6, CRIMSON, 255);
    }
    text(&FONT_SMALL, 40, H - 40, "Developed by GAME FREAK inc.", MUTED, 0);
}

static void info(int x, int y, const char *label, const char *value)
{
    text(&FONT_SMALL, x, y, label, MUTED, 0);
    text(&FONT_BODY, x, y + 24, value, WHITE, 0);
}

static void continue_card(const PlatScene *s, int x, int y, int w, int on)
{
    Rgb accent = s->female ? (Rgb){196, 66, 112} : (Rgb){52, 102, 184},
        deep = s->female ? (Rgb){104, 30, 66} : (Rgb){26, 48, 100};
    char value[40];

    if (on) {                                   /* moldura de foco */
        plate(x - 6, y - 6, w + 12, 248, 26, GOLD, CRIMSON, 255);
    }
    panel(x, y, w, 236, 248);
    plate(x + 2, y + 2, w - 4, 72, 21, accent, deep, on ? 255u : 190u);
    rect(x + 2, y + 74, w - 4, 2, PLATINUM, 220);
    diamond(x + 40, y + 38, 12, on ? GOLD : PLATINUM, 255);
    text(&FONT_TITLE, x + 66, y + 38 - FONT_TITLE.line / 2, "Continue", WHITE, 0);
    text(&FONT_TITLE, x + w - 30 - text_width(&FONT_TITLE, s->name),
         y + 38 - FONT_TITLE.line / 2, s->name, WHITE, 0);

    snprintf(value, sizeof value, "%u:%02u", s->hours, s->minutes);
    info(x + 30, y + 90, "PLAY TIME", value);
    rect(x + 196, y + 94, 2, 48, SLATE, 255);
    if (s->pokedex) snprintf(value, sizeof value, "%u seen", s->seen);
    else snprintf(value, sizeof value, "---");
    info(x + 222, y + 90, "POK\xe9" "DEX", value);
    rect(x + 388, y + 94, 2, 48, SLATE, 255);
    snprintf(value, sizeof value, "$%u", s->money);
    info(x + 414, y + 90, "MONEY", value);

    rect(x + 24, y + 154, w - 48, 1, SLATE, 255);
    text(&FONT_SMALL, x + 30, y + 184, "BADGES", MUTED, 0);
    for (unsigned i = 0; i < 8u; i++) {
        int cx = x + 160 + (int)i * 52, got = i < s->badges;
        diamond(cx, y + 196, 20, got ? GOLD : SLATE, 255);
        diamond(cx, y + 196, 15, got ? (Rgb){255, 226, 140} : INK, 255);
    }
}

static void main_menu(const PlatScene *s)
{
    static const char *const labels[PLAT_MAIN_MENU_OPTIONS] = {
        "Continue", "New Game", "Mystery Gift", "Link with Pok\xe9mon Ranger",
        "Migrate from GBA", "Connect to Wii", "Nintendo WFC Settings",
        "Wii Message Settings"
    };
    /* ícones originais do menu do jogo: Pokédex, ficha, opções... */
    static const uint8_t art_id[PLAT_MAIN_MENU_OPTIONS] = {3, 3, 2, 1, 1, 5, 5, 5};
    const int x = 72, w = 600;
    int height = 0, y;

    backdrop_blit(s, 330, 190);
    /* estilhaços sobre o Giratina escurecido */
    for (int yy = 0; yy < H; yy++) {
        int edge = 760 - yy / 4;
        rect(0, yy, edge, 1, INK, 170);
        rect(edge, yy, 3, 1, PLATINUM, 150);
        rect(edge + 9, yy, 2, 1, GOLD, 150);
    }
    logo_blit(s->logo, 744, 28, 2, 1);

    for (unsigned i = 0; i < PLAT_MAIN_MENU_OPTIONS; i++)
        if (s->shown[i]) height += i == 0u ? 256 : 66;
    y = (H - 60 - height) / 2;
    if (y < 14) y = 14;

    for (unsigned i = 0; i < PLAT_MAIN_MENU_OPTIONS; i++) {
        int on = s->focused == i;
        const PlatIcon *art;

        if (!s->shown[i]) continue;
        if (i == 0u) {
            continue_card(s, x, y, w, on);
            y += 256;
            continue;
        }
        if (on) brush(x - 8, y, w + 40, 58);   /* o ícone colorido marca a linha */
        else panel(x, y, w, 58, 232);
        disc(x + 50, y + 29, 23, on ? CHARCOAL : SLATE, 255);
        art = plat_assets_menu_icon(art_id[i], on);
        if (art) icon(art, x + 50, y + 29, 2);
        text(&FONT_BODY, x + 92, y + 29 - FONT_BODY.line / 2, labels[i],
             on ? INK : WHITE, w - 120);
        y += 66;
    }

    footer();
    hint(hint(x, H - 46, "A", "Select"), H - 46, "B", "Back");
}

void plat_hud_draw_scene(uint8_t *canvas, const PlatScene *scene)
{
    if (!canvas || !scene) return;
    kit_target(canvas);
    if (scene->kind == PLAT_SCENE_TITLE) title(scene);
    else if (scene->kind == PLAT_SCENE_MAIN_MENU) main_menu(scene);
}
