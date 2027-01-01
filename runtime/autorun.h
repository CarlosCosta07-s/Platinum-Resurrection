#ifndef PLAT_AUTORUN_H
#define PLAT_AUTORUN_H

#include <stdint.h>

/*
 * Aplica corrida automática somente ao movimento livre no campo.
 * pressed usa os bits lógicos DS; direções = bits 4..7 e B = bit 1.
 */
uint16_t plat_autorun_apply(uint16_t pressed, int enabled,
                            int field_active, int menu_active,
                            int dialog_active, int card_active);

#endif
