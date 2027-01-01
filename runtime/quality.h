#ifndef PLAT_QUALITY_H
#define PLAT_QUALITY_H

#include <stdint.h>

/* Escala de renderização 3D: 1x (nativa) ou 2x (quatro vezes mais pixels). */
void plat_quality_init(void);
void plat_quality_cycle(void);
void plat_quality_set(unsigned scale);
unsigned plat_quality_scale(void);
const char *plat_quality_name(void);

#endif
