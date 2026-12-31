#ifndef PLAT_SAVE_MENU_H
#define PLAT_SAVE_MENU_H

#include <SDL.h>

/* Exibe o seletor de slot antes de iniciar a execução do jogo.
 * Retorna 1 quando um slot manual válido foi escolhido; 0 ao sair. */
int save_menu_run(SDL_Renderer *renderer, unsigned initial_slot,
                  unsigned *selected_slot);

#endif
