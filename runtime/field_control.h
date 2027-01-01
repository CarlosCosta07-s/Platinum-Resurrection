#ifndef PLAT_FIELD_CONTROL_H
#define PLAT_FIELD_CONTROL_H

#include <stdint.h>

/* Observa a rotina original do campo e consulta se ela aceita movimento. */
void plat_field_control_init(uint32_t field_process_entry);
void plat_field_control_observe(uint32_t pc, uint32_t field_system,
                                unsigned long frame);
int plat_field_control_can_move(unsigned long frame);

#endif
