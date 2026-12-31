#ifndef PLAT_UI_H
#define PLAT_UI_H

#include <stdint.h>

/*
 * Composição widescreen independente da lógica do jogo.
 * source_scale é a resolução entregue pelo compositor DS: 1x ou 2x.
 */
#define PLAT_UI_SINGLE_WIDTH  512
#define PLAT_UI_SINGLE_HEIGHT 288
#define PLAT_UI_MAX_SCALE     2

int plat_ui_single_enabled(void);
void plat_ui_toggle(void);

const uint8_t *plat_ui_compose(const uint8_t *top, const uint8_t *bottom,
                              unsigned source_scale, int menu_focus,
                              int *width, int *height,
                              int *touch_x, int *touch_y,
                              int *touch_width, int *touch_height);

#endif
