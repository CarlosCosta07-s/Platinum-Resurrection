#ifndef PLAT_TITLE_SCENE_H
#define PLAT_TITLE_SCENE_H

#include <stdint.h>

/*
 * Tela de título e menu principal no modo de tela única. O jogo continua
 * controlando tudo; aqui só se lê o estado e se desenha o quadro inteiro.
 */
#define PLAT_LOGO_W 256
#define PLAT_LOGO_H 192
#define PLAT_MAIN_MENU_OPTIONS 8

typedef enum { PLAT_SCENE_NONE, PLAT_SCENE_TITLE, PLAT_SCENE_MAIN_MENU } PlatSceneKind;

typedef struct {
    PlatSceneKind kind;
    const uint8_t *backdrop;   /* Giratina 256N x 192N (NULL se não houver) */
    unsigned backdrop_scale;
    const uint8_t *logo;       /* 256x192 RGBA com transparência, ou NULL */
    int press_start;           /* o jogo está mostrando "PRESS START" */
    /* menu principal */
    unsigned focused;          /* enum MainMenuOption */
    uint8_t shown[PLAT_MAIN_MENU_OPTIONS];
    char name[12];
    int female, pokedex;
    unsigned hours, minutes, badges, seen, money;
} PlatScene;

void plat_title_init(uint32_t title_main, uint32_t main_menu_main);
void plat_title_observe(uint32_t pc, uint32_t app_manager);
PlatSceneKind plat_title_scene(void);
/* Desenha a cena sobre o quadro 1280x720; não faz nada sem cena ativa. */
void plat_title_draw(uint8_t *canvas);
void plat_title_advance_frame(void);

#endif
