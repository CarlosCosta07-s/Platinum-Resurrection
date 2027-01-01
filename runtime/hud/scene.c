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
        round_rect(232, 564, 336, 68, 34, INK, 225);
        medal(270, 598, 20, GOLD, "A", &FONT_BODY);
        text(&FONT_BODY, 306, 598 - FONT_BODY.line / 2, "PRESS START", CREAM, 0);
    }
    text(&FONT_SMALL, 40, H - 40, "Developed by GAME FREAK inc.", MUTED, 0);
}

static void info(int x, int y, const char *label, const char *value, Rgb l, Rgb v)
{
    text(&FONT_SMALL, x, y, label, l, 0);
    text(&FONT_BODY, x, y + 24, value, v, 0);
}

static void continue_card(const PlatScene *s, int x, int y, int w, int on)
{
    Rgb base = on ? CREAM : CHARCOAL, strong = on ? INK : WHITE,
        soft = on ? SLATE : MUTED,
        accent = s->female ? (Rgb){214, 98, 130} : (Rgb){74, 128, 204};
    char value[40];

    round_rect(x, y, w, 236, 18, base, on ? 255u : 218u);
    round_rect(x + 20, y + 22, 8, 46, 4, accent, 255);
    text(&FONT_TITLE, x + 44, y + 18, "Continue", strong, 0);
    text(&FONT_TITLE, x + w - 28 - text_width(&FONT_TITLE, s->name), y + 18,
         s->name, accent, 0);
    rect(x + 24, y + 82, w - 48, 2, soft, 90);

    snprintf(value, sizeof value, "%u:%02u", s->hours, s->minutes);
    info(x + 28, y + 96, "PLAY TIME", value, soft, strong);
    if (s->pokedex) {
        snprintf(value, sizeof value, "%u seen", s->seen);
        info(x + 220, y + 96, "POK\xe9" "DEX", value, soft, strong);
    }
    snprintf(value, sizeof value, "$%u", s->money);
    info(x + 412, y + 96, "MONEY", value, soft, strong);

    text(&FONT_SMALL, x + 28, y + 164, "BADGES", soft, 0);
    for (unsigned i = 0; i < 8u; i++) {
        int cx = x + 42 + (int)i * 40;
        disc(cx, y + 206, 13, soft, i < s->badges ? 255u : 70u);
        if (i < s->badges) disc(cx, y + 206, 9, GOLD, 255);
    }
}

static void main_menu(const PlatScene *s)
{
    static const char *const labels[PLAT_MAIN_MENU_OPTIONS] = {
        "Continue", "New Game", "Mystery Gift", "Link with Pok\xe9mon Ranger",
        "Migrate from GBA", "Connect to Wii", "Nintendo WFC Settings",
        "Wii Message Settings"
    };
    const int x = 64, w = 600;
    int height = 0, y;

    backdrop_blit(s, 300, 120);
    logo_blit(s->logo, 736, 24, 2, 1);

    for (unsigned i = 0; i < PLAT_MAIN_MENU_OPTIONS; i++)
        if (s->shown[i]) height += i == 0u ? 248 : 62;
    y = (H - 56 - height) / 2;
    if (y < 16) y = 16;

    for (unsigned i = 0; i < PLAT_MAIN_MENU_OPTIONS; i++) {
        int on = s->focused == i;

        if (!s->shown[i]) continue;
        if (i == 0u) {
            continue_card(s, x, y, w, on);
            y += 248;
            continue;
        }
        if (on) brush(x - 8, y, w + 40, 54);
        else round_rect(x, y, w, 54, 14, CHARCOAL, 205);
        disc(x + 30, y + 27, 7, on ? INK : GOLD, 255);
        text(&FONT_BODY, x + 56, y + 27 - FONT_BODY.line / 2, labels[i],
             on ? INK : WHITE, w - 80);
        y += 62;
    }

    rect(0, H - 56, W, 56, INK, 225);
    hint(hint(64, H - 45, "A", "Select"), H - 45, "B", "Back");
}

void plat_hud_draw_scene(uint8_t *canvas, const PlatScene *scene)
{
    if (!canvas || !scene) return;
    kit_target(canvas);
    if (scene->kind == PLAT_SCENE_TITLE) title(scene);
    else if (scene->kind == PLAT_SCENE_MAIN_MENU) main_menu(scene);
}
