#ifndef PLAT_AUDIO_ASSETS_H
#define PLAT_AUDIO_ASSETS_H

#include "audio_data.h"

int plat_audio_assets_init(void);
void plat_audio_assets_shutdown(void);
int plat_audio_assets_ready(void);
const PlatSdat *plat_audio_assets_sdat(void);

#endif
