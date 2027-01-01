#ifndef PLAT_INTERACTION_BUFFER_H
#define PLAT_INTERACTION_BUFFER_H

#include <stdint.h>

/*
 * Mantém um toque de interação A por uma janela curta e gera bordas separadas
 * enquanto o jogador segura A. O jogo original continua decidindo quando
 * movimento, interação ou script podem ser processados.
 */
void plat_interaction_buffer_reset(void);
uint16_t plat_interaction_buffer_apply(uint16_t held_keys, int enabled,
                                       int field_active, int map_transitioning,
                                       unsigned long frame);

#endif
