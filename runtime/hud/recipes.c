/* Escolhe a receita da tela que o jogo está mostrando (como no eidos). */
#include "kit.h"

void plat_hud_draw(uint8_t *canvas, const PlatView *view,
                   const PlatLayout *layout,
                   const uint8_t *top, unsigned source_scale)
{
    if (!canvas || !view || !layout) return;
    kit_target(canvas);
    switch (view->kind) {
    case PLAT_VIEW_PAUSE: recipe_pause(view); break;
    case PLAT_VIEW_CHOICE:
    case PLAT_VIEW_LIST: recipe_box_menu(view, layout); break;
    case PLAT_VIEW_BAG: recipe_bag(view, top, source_scale); break;
    default: break;
    }
}

void plat_hud_draw_cursor(uint8_t *canvas, const PlatLayout *l,
                          unsigned x, unsigned y)
{
    int cx, cy;

    if (!canvas || !l || l->bottom_w <= 0) return;
    kit_target(canvas);
    cx = l->bottom_x + (int)x * l->bottom_w / 256;
    cy = l->bottom_y + (int)y * l->bottom_h / 192;
    disc(cx, cy, 15, INK, 190);
    disc(cx, cy, 11, CREAM, 255);
    disc(cx, cy, 4, GOLD, 255);
}
