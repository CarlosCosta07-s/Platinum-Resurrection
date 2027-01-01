#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bindings.h"

int main(void)
{
    char keyboard[40], gamepad[24];

    remove("build/controls.cfg");
    plat_bindings_load("build");

    /* Padrão compatível com o mapeamento antigo, inclusive o segundo atalho de Select. */
    assert(plat_bindings_keyboard(0, 0) == SDL_SCANCODE_X);
    assert(plat_bindings_keyboard(1, 0) == SDL_SCANCODE_Z);
    assert(plat_bindings_keyboard(2, 0) == SDL_SCANCODE_BACKSPACE);
    assert(plat_bindings_keyboard(2, 1) == SDL_SCANCODE_RSHIFT);
    assert(plat_bindings_gamepad(0) == SDL_CONTROLLER_BUTTON_A);
    assert(plat_bindings_gamepad(11) == SDL_CONTROLLER_BUTTON_Y);

    /* Reatribuir uma tecla já usada troca os vínculos em vez de duplicá-los. */
    assert(plat_bindings_set_keyboard(0, SDL_SCANCODE_A));
    assert(plat_bindings_keyboard(0, 0) == SDL_SCANCODE_A);
    assert(plat_bindings_keyboard(11, 0) == SDL_SCANCODE_X);
    assert(plat_bindings_set_keyboard(2, SDL_SCANCODE_RSHIFT));
    assert(plat_bindings_keyboard(2, 0) == SDL_SCANCODE_RSHIFT);
    assert(plat_bindings_keyboard(2, 1) == SDL_SCANCODE_UNKNOWN);

    /* Teclas reservadas para atalhos globais não podem ser capturadas. */
    assert(!plat_bindings_set_keyboard(0, SDL_SCANCODE_F1));
    assert(!plat_bindings_set_keyboard(0, SDL_SCANCODE_ESCAPE));
    assert(!plat_bindings_set_keyboard(0, SDL_SCANCODE_TAB));

    /* O mesmo princípio de troca vale para os botões do gamepad. */
    assert(plat_bindings_set_gamepad(0, SDL_CONTROLLER_BUTTON_Y));
    assert(plat_bindings_gamepad(0) == SDL_CONTROLLER_BUTTON_Y);
    assert(plat_bindings_gamepad(11) == SDL_CONTROLLER_BUTTON_A);
    assert(!plat_bindings_set_gamepad(0, SDL_CONTROLLER_BUTTON_LEFTSTICK));

    plat_bindings_keyboard_label(2, keyboard, sizeof keyboard);
    plat_bindings_gamepad_label(0, gamepad, sizeof gamepad);
    assert(keyboard[0] != '\0');
    assert(strcmp(gamepad, "Y") == 0);

    /* Os mapas persistem e são recuperados sem perder a unicidade. */
    plat_bindings_load("build");
    assert(plat_bindings_keyboard(0, 0) == SDL_SCANCODE_A);
    assert(plat_bindings_keyboard(11, 0) == SDL_SCANCODE_X);
    assert(plat_bindings_gamepad(0) == SDL_CONTROLLER_BUTTON_Y);
    assert(plat_bindings_gamepad(11) == SDL_CONTROLLER_BUTTON_A);

    remove("build/controls.cfg");
    puts("configurable input bindings test: PASS");
    return 0;
}
