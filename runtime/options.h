#ifndef PLAT_OPTIONS_H
#define PLAT_OPTIONS_H

#include <stdint.h>

/*
 * Tela de opções do port. Abre no lugar das opções do jogo (e então inclui a
 * aba "Game") ou a qualquer momento com F1 / L3. Enquanto está aberta, o jogo
 * não recebe botões.
 */
#define PLAT_OPT_MAX_ROWS 8
#define PLAT_OPT_CONTROL_ROWS 12u

/* geometria no quadro 1280x720, comum ao desenho e ao mouse */
#define PLAT_OPT_TAB_X 50
#define PLAT_OPT_TAB_Y 92
#define PLAT_OPT_TAB_W 200
#define PLAT_OPT_TAB_H 48
#define PLAT_OPT_ROW_X 50
#define PLAT_OPT_ROW_Y 164
#define PLAT_OPT_ROW_W 800
#define PLAT_OPT_ROW_H 60
#define PLAT_OPT_LEFT_X 500      /* seta "anterior"; à direita dela, "próximo" */
#define PLAT_OPT_CLOSE_X 1070
#define PLAT_OPT_CLOSE_Y 28
#define PLAT_OPT_CLOSE_W 160
#define PLAT_OPT_CLOSE_H 44

typedef enum { PLAT_TAB_GAME, PLAT_TAB_VIDEO, PLAT_TAB_COMFORT, PLAT_TAB_CONTROLS } PlatTab;

typedef struct {
    int open;
    unsigned tab_count, tab;             /* índice em tabs[] */
    PlatTab tabs[4];
    unsigned row_count, row;
    const char *labels[PLAT_OPT_MAX_ROWS];
    char values[PLAT_OPT_MAX_ROWS][20];
    const char *help;
    const char *control_labels[PLAT_OPT_CONTROL_ROWS];
    char control_keyboard[PLAT_OPT_CONTROL_ROWS][40];
    char control_gamepad[PLAT_OPT_CONTROL_ROWS][24];
    unsigned control_device;             /* 0 = teclado, 1 = gamepad */
    int control_capture;
    char control_status[72];
} PlatOptionsView;

void plat_options_init(uint32_t game_options_main);
void plat_options_observe(uint32_t pc, uint32_t app_manager);
/* Botões apertados (bits do DS, 10 = X, 11 = Y) -> o que o jogo deve ver. */
uint16_t plat_options_filter(uint16_t pressed);
int plat_options_is_open(void);
void plat_options_toggle(void);                 /* F1 / L3 */
void plat_options_click(int x, int y);          /* mouse, no quadro 1280x720 */
int plat_options_capture_active(void);
int plat_options_capture_keyboard(int scancode);
int plat_options_capture_gamepad(int button);
void plat_options_capture_cancel(void);
void plat_options_view(PlatOptionsView *view);
void plat_options_advance_frame(void);

#endif
