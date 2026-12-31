#ifndef PLAT_NATIVE_MENU_H
#define PLAT_NATIVE_MENU_H
#include <stdint.h>

/*
 * Substituição visual em camadas:
 * - StartMenu_Main: menu de pausa e suas opções desbloqueadas;
 * - Menu_ProcessInput/WithSound: menus simples baseados em MenuTemplate.
 * As rotinas originais continuam recebendo toda a entrada e executando ações.
 */
void plat_native_menu_init(uint32_t start_menu_entry,
                           uint32_t menu_process_input_entry,
                           uint32_t menu_process_input_sound_entry);
void plat_native_menu_observe(uint32_t pc, uint32_t argument0);
int plat_native_menu_is_active(void);
void plat_native_menu_render(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale);
void plat_native_menu_render_standard(uint8_t *rgba, unsigned width,
                                      unsigned height, unsigned scale,
                                      int bottom_screen);
void plat_native_menu_advance_frame(void);

/* Acesso de leitura para testes, sem expor ou alterar o estado do jogo. */
int plat_native_menu_get_state(unsigned *count, unsigned *cursor,
                               uint8_t *options, unsigned capacity);
#endif
