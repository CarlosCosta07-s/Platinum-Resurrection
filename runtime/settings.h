#ifndef PLAT_SETTINGS_H
#define PLAT_SETTINGS_H

/* Preferências do port (PC), gravadas em settings.cfg na pasta dos saves. */
typedef enum {
    PLAT_SET_FULLSCREEN,     /* 0/1 */
    PLAT_SET_LAYOUT,         /* 0 = tela única, 1 = duas telas */
    PLAT_SET_SCALE_3D,       /* 0 = nativa, 1 = 2x */
    PLAT_SET_FILTER,         /* 0 = nítido, 1 = suave */
    PLAT_SET_CAMERA,         /* presets de camera.h */
    PLAT_SET_SHOW_FPS,       /* 0/1 */
    PLAT_SET_TURBO_SPEED,    /* 0=2x 1=3x 2=4x 3=sem limite */
    PLAT_SET_TURBO_MODE,     /* 0 = segurar, 1 = alternar */
    PLAT_SET_BACKGROUND,     /* sem foco: 0 = continua, 1 = pausa */
    PLAT_SET_AUTO_RUN,        /* 0 = executar com B, 1 = corrida automática ao mover */
    PLAT_SET_STICK_DEADZONE,  /* limites progressivos para o analógico esquerdo */
    PLAT_SET_CURSOR_DEADZONE, /* limites progressivos para o analógico direito */
    PLAT_SET_CURSOR_SPEED,    /* velocidade do cursor de toque */
    PLAT_SET_VOLUME,          /* 0..10, em passos de 10% */
    PLAT_SET_COUNT
} PlatSetting;

/* Lê o arquivo; directory NULL mantém tudo só em memória. */
void plat_settings_load(const char *directory);
int plat_setting(PlatSetting s);
int plat_setting_choices(PlatSetting s);
void plat_setting_step(PlatSetting s, int delta);   /* dá a volta e grava */
/* Variáveis de ambiente (PLAT_3D_SCALE...) valem para a execução atual. */
void plat_setting_override(PlatSetting s, int value);

#endif
