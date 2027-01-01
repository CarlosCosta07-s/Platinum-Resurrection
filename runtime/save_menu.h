#ifndef PLAT_SAVE_MENU_H
#define PLAT_SAVE_MENU_H

#include <SDL.h>

/* Exibe o seletor de slot antes de iniciar a execução do jogo.
 * Em Manage: Delete/X apaga após confirmação; R/RB restaura autosave após
 * confirmação para o slot selecionado. Retorna 1 ao escolher um slot manual. */
int save_menu_run(SDL_Renderer *renderer, unsigned initial_slot,
                  unsigned *selected_slot);

#endif
