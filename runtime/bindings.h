#ifndef PLAT_BINDINGS_H
#define PLAT_BINDINGS_H

#include <stddef.h>

#define PLAT_BINDING_ACTION_COUNT 12u

/* A ordem corresponde aos doze botões lógicos do Nintendo DS. */
const char *plat_bindings_action_name(unsigned action);

/* directory é a mesma pasta de preferências usada por settings.cfg. */
void plat_bindings_load(const char *directory);
int plat_bindings_keyboard(unsigned action, unsigned slot);
int plat_bindings_gamepad(unsigned action);
void plat_bindings_keyboard_label(unsigned action, char *out, size_t size);
void plat_bindings_gamepad_label(unsigned action, char *out, size_t size);

/* Troca automaticamente o vínculo anterior, evitando comandos duplicados. */
int plat_bindings_set_keyboard(unsigned action, int scancode);
int plat_bindings_set_gamepad(unsigned action, int button);

#endif
