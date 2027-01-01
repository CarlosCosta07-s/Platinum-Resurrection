#ifndef PLAT_UI_H
#define PLAT_UI_H

#include <stdint.h>

/*
 * Composição de tela única (padrão), em um quadro fixo de 1280x720.
 *
 * - No campo, o mundo ocupa o quadro inteiro. A tela de toque só aparece
 *   quando é pedida, para não cobrir diálogos e escolhas.
 * - Fora do campo (introdução, batalha, aplicações), as duas telas ficam lado
 *   a lado, em escala inteira, sem esticar e sem sobreposição.
 */
#define PLAT_UI_SINGLE_WIDTH  1280
#define PLAT_UI_SINGLE_HEIGHT 720

typedef struct {
    int top_x, top_y, top_w, top_h;
    int bottom_x, bottom_y, bottom_w, bottom_h;   /* largura 0 = escondida */
} PlatLayout;

int plat_ui_single_enabled(void);
void plat_ui_set_single(int enabled);
void plat_ui_toggle(void);
PlatLayout plat_ui_layout(int field, int show_touch);

/* source_scale é a resolução entregue pelo compositor DS: 1x ou 2x. */
uint8_t *plat_ui_compose(const uint8_t *top, const uint8_t *bottom,
                         unsigned source_scale, const PlatLayout *layout);

#endif
