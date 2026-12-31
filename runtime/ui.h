#ifndef PLAT_UI_H
#define PLAT_UI_H

#include <stdint.h>

/*
 * Interface de apresentação de uma tela do Platinum Resurrection.
 *
 * A primeira etapa mantém o jogo e seus dois framebuffers DS intactos.
 * Ela compõe a tela superior como mundo principal e a tela inferior como
 * painel de toque flutuante em uma janela 16:9. As próximas receitas poderão
 * substituir esse painel por controles redesenhados a partir do estado real
 * do jogo.
 */

#define PLAT_UI_SINGLE_WIDTH  512
#define PLAT_UI_SINGLE_HEIGHT 288

int plat_ui_single_enabled(void);
void plat_ui_toggle(void);

/*
 * Compõe top/bottom (256x192 RGBA cada) em um quadro 512x288 RGBA.
 * O retângulo de toque retornado está em coordenadas do quadro composto e
 * corresponde, proporcionalmente, à tela inferior original.
 * O buffer retornado pertence ao módulo e permanece válido até a próxima
 * chamada.
 */
const uint8_t *plat_ui_compose(const uint8_t *top, const uint8_t *bottom,
                              int *width, int *height,
                              int *touch_x, int *touch_y,
                              int *touch_width, int *touch_height);

#endif
