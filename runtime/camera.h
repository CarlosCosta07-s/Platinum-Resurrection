#ifndef PLAT_CAMERA_H
#define PLAT_CAMERA_H

#include "g3d.h"

/* Presets widescreen que preservam a proporção da cena no quadro 16:9. */
void plat_camera_init(void);
void plat_camera_apply(int single_screen);
void plat_camera_cycle(void);
void plat_camera_set(unsigned preset);
unsigned plat_camera_preset(void);
const char *plat_camera_name(void);

/* Ajusta a matriz de clip derivada sem alterar a projeção original do jogo. */
void plat_camera_adjust_clip(G3dMtx *clip);

#endif
