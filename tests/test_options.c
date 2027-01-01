/* Opções do port: navegação, mouse, gravação e aba do jogo. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>

#include "options.h"
#include "settings.h"
#include "bindings.h"

static uint8_t ram[0x400000];
uint32_t mem_r32(uint32_t a) { uint32_t v; memcpy(&v, ram + (a - 0x02000000u), 4); return v; }
uint16_t mem_r16(uint32_t a) { uint16_t v; memcpy(&v, ram + (a - 0x02000000u), 2); return v; }
void mem_w32(uint32_t a, uint32_t v) { memcpy(ram + (a - 0x02000000u), &v, 4); }
void mem_w16(uint32_t a, uint16_t v) { memcpy(ram + (a - 0x02000000u), &v, 2); }

static void press(uint16_t key)
{
    assert(plat_options_filter(key) == 0u || !plat_options_is_open());
    plat_options_filter(0);
}

int main(void)
{
    const uint32_t app = 0x02000100u, data = 0x02001000u, entry = 0x021D0000u;
    const unsigned counts[7] = {3, 2, 2, 2, 3, 20, 0};
    PlatOptionsView v;

    remove("./settings.cfg");
    remove("./controls.cfg");
    plat_settings_load(".");
    plat_bindings_load(".");
    plat_options_init(entry);

    /* fechada: os botões passam direto */
    assert(plat_options_filter(0x001u) == 0x001u);
    plat_options_filter(0);

    plat_options_toggle();
    assert(plat_options_is_open());
    plat_options_view(&v);
    assert(v.tabs[v.tab] == PLAT_TAB_VIDEO && v.row_count == 6u);
    assert(!strcmp(v.labels[0], "Screen Layout"));
    assert(!strcmp(v.values[0], "Single screen"));
    press(0x010u);                                  /* Single -> Dual screen */
    assert(plat_setting(PLAT_SET_LAYOUT) == 1);
    press(0x080u);                                  /* Display */
    press(0x010u);                                  /* Window -> Fullscreen */
    assert(plat_setting(PLAT_SET_FULLSCREEN) == 1);
    press(0x080u);                                  /* 3D Resolution */
    press(0x010u);                                  /* Native -> 2x */
    assert(plat_setting(PLAT_SET_SCALE_3D) == 1);
    plat_options_click(PLAT_OPT_LEFT_X + 200, PLAT_OPT_ROW_Y + 10);
    assert(plat_setting(PLAT_SET_LAYOUT) == 0);     /* Mouse: Dual -> Single */
    plat_options_click(PLAT_OPT_CLOSE_X + 5, PLAT_OPT_CLOSE_Y + 5);
    assert(!plat_options_is_open());
    plat_settings_load(".");                        /* ficou gravado */
    assert(plat_setting(PLAT_SET_SCALE_3D) == 1);
    assert(plat_setting(PLAT_SET_FULLSCREEN) == 1);
    assert(plat_setting(PLAT_SET_LAYOUT) == 0);

    /* o botão que fechou não chega ao jogo até ser solto */
    plat_options_toggle();
    assert(plat_options_filter(0x002u) == 0u);
    assert(plat_options_filter(0x002u) == 0u);
    assert(plat_options_filter(0) == 0u);

    /* aba do jogo, lida e escrita na memória das opções originais */
    mem_w32(app + 28u, data);
    mem_w32(data + 4u, 2u);
    for (unsigned i = 0; i < 7u; i++) mem_w16(data + 92u + i * 84u, (uint16_t)counts[i]);
    plat_options_observe(entry, app);
    plat_options_view(&v);
    assert(v.open && v.tabs[0] == PLAT_TAB_GAME && v.row_count == 6u);
    assert(!strcmp(v.values[0], "Slow"));
    press(0x020u);                                  /* esquerda dá a volta */
    assert(mem_r16(data + 94u) == 2u);
    press(0x002u);                                  /* B confirma e sai */
    assert(mem_r32(data + 4u) == 6u);
    assert((mem_r32(data + 16u) & 3u) == 1u);

    /* O menu original termina a observação alguns quadros depois do fechamento. */
    for (unsigned i = 0; i < 4u; i++) plat_options_advance_frame();

    /* A aba Controls agora permite remapear teclado e gamepad. */
    plat_options_toggle();
    press(0x100u);                                /* Controls */
    press(0x100u);                                /* Video -> Comfort -> Controls */
    plat_options_view(&v);
    assert(v.open && v.tabs[v.tab] == PLAT_TAB_CONTROLS);
    assert(v.row_count == PLAT_OPT_CONTROL_ROWS);
    assert(!strcmp(v.control_keyboard[0], "X"));
    assert(!strcmp(v.control_gamepad[0], "A"));

    /* Mouse mantém troca de abas acessível enquanto Controls está aberta. */
    plat_options_click(PLAT_OPT_TAB_X + 10, PLAT_OPT_TAB_Y + 10);
    plat_options_view(&v);
    assert(v.tabs[v.tab] == PLAT_TAB_VIDEO);
    plat_options_click(PLAT_OPT_TAB_X + 2 * PLAT_OPT_TAB_W + 10,
                       PLAT_OPT_TAB_Y + 10);
    plat_options_view(&v);
    assert(v.tabs[v.tab] == PLAT_TAB_CONTROLS);

    press(0x080u);                                /* seleciona Back / Run */
    press(0x001u);                                /* iniciar captura de teclado */
    assert(plat_options_capture_active());
    assert(!plat_options_capture_keyboard(SDL_SCANCODE_F1));
    assert(plat_options_capture_active());
    assert(plat_options_capture_keyboard(SDL_SCANCODE_E));
    assert(!plat_options_capture_active());
    assert(plat_bindings_keyboard(1, 0) == SDL_SCANCODE_E);

    press(0x010u);                                /* selecionar coluna gamepad */
    press(0x001u);                                /* iniciar captura */
    assert(plat_options_capture_active());
    assert(plat_options_capture_gamepad(SDL_CONTROLLER_BUTTON_X));
    assert(plat_bindings_gamepad(1) == SDL_CONTROLLER_BUTTON_X);
    assert(plat_bindings_gamepad(10) == SDL_CONTROLLER_BUTTON_B);
    /* É possível fechar com o mouse mesmo no meio de uma captura. */
    plat_options_click(315 + 10, PLAT_OPT_ROW_Y + 62 + 5);
    assert(plat_options_capture_active());
    plat_options_click(PLAT_OPT_CLOSE_X + 5, PLAT_OPT_CLOSE_Y + 5);
    assert(!plat_options_is_open());
    assert(!plat_options_capture_active());

    /* A aba Comfort oferece corrida automática e ajustes dos dois analógicos. */
    plat_options_toggle();
    press(0x100u);                                /* Video -> Comfort */
    plat_options_view(&v);
    assert(v.open && v.tabs[v.tab] == PLAT_TAB_COMFORT);
    assert(v.row_count == 8u);
    assert(!strcmp(v.values[3], "Off"));
    assert(!strcmp(v.values[4], "Original"));
    assert(!strcmp(v.values[5], "Original"));
    assert(!strcmp(v.values[6], "Normal"));

    press(0x080u);                                /* Turbo Button */
    press(0x080u);                                /* Window Unfocused */
    press(0x080u);                                /* Auto Run */
    press(0x010u);                                /* liga */
    assert(plat_setting(PLAT_SET_AUTO_RUN) == 1);
    press(0x080u);                                /* Move Stick Deadzone */
    press(0x010u);                                /* Very high */
    assert(plat_setting(PLAT_SET_STICK_DEADZONE) == 3);
    press(0x080u);                                /* Touch Stick Deadzone */
    press(0x010u);                                /* High */
    assert(plat_setting(PLAT_SET_CURSOR_DEADZONE) == 2);
    press(0x080u);                                /* Touch Cursor Speed */
    press(0x010u);                                /* Fast */
    assert(plat_setting(PLAT_SET_CURSOR_SPEED) == 2);
    press(0x002u);                                /* fecha e persiste */

    plat_settings_load(".");
    assert(plat_setting(PLAT_SET_AUTO_RUN) == 1);
    assert(plat_setting(PLAT_SET_STICK_DEADZONE) == 3);
    assert(plat_setting(PLAT_SET_CURSOR_DEADZONE) == 2);
    assert(plat_setting(PLAT_SET_CURSOR_SPEED) == 2);

    remove("./settings.cfg");
    remove("./controls.cfg");
    puts("port options test: PASS");
    return 0;
}
