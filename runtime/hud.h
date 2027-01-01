#ifndef PLAT_HUD_H
#define PLAT_HUD_H

#include <stdint.h>

#include "native_menu.h"
#include "ui.h"

/*
 * Interface moderna do modo de tela única: desenhada por cima do quadro
 * 1280x720, com fonte própria. A lógica dos menus continua sendo a do jogo.
 * top/source_scale servem para reaproveitar a descrição de item da Bolsa.
 */
void plat_hud_draw(uint8_t *canvas, const PlatView *view,
                   const PlatLayout *layout,
                   const uint8_t *top, unsigned source_scale);

/* Cursor de toque do gamepad, em coordenadas DS. */
void plat_hud_draw_cursor(uint8_t *canvas, const PlatLayout *layout,
                          unsigned x, unsigned y);

#endif
