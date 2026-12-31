#ifndef PLAT_NATIVE_MENU_H
#define PLAT_NATIVE_MENU_H
#include <stdint.h>

/*
 * Substituição visual em camadas:
 * - StartMenu_Main: menu de pausa e suas opções desbloqueadas;
 * - Menu_ProcessInput/WithSound: menus simples baseados em MenuTemplate;
 * - ListMenu_ProcessInput: listas roláveis, posição, cursor e cabeçalhos.
 * O jogo original continua controlando a entrada, a confirmação e os callbacks.
 */
void plat_native_menu_init(uint32_t start_menu_entry,
                           uint32_t menu_process_input_entry,
                           uint32_t menu_process_input_sound_entry,
                           uint32_t list_menu_process_entry);
void plat_native_menu_observe(uint32_t pc, uint32_t argument0);
int plat_native_menu_is_active(void);
void plat_native_menu_render(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale);
void plat_native_menu_render_standard(uint8_t *rgba, unsigned width,
                                      unsigned height, unsigned scale,
                                      int bottom_screen);
void plat_native_menu_render_list(uint8_t *rgba, unsigned width,
                                  unsigned height, unsigned scale,
                                  int bottom_screen);
void plat_native_menu_advance_frame(void);

/* Acesso de leitura para testes, sem expor ou alterar o estado do jogo. */
int plat_native_menu_get_state(unsigned *count, unsigned *cursor,
                               uint8_t *options, unsigned capacity);
int plat_native_menu_get_list_state(unsigned *count, unsigned *max_display,
                                    unsigned *list_pos, unsigned *cursor_pos,
                                    unsigned *screen);
int plat_native_menu_get_bag_state(unsigned *pocket_type,
                                   unsigned *accessible_pockets,
                                   unsigned *occupied_items,
                                   unsigned *selected_item,
                                   unsigned *selected_quantity);
#endif
