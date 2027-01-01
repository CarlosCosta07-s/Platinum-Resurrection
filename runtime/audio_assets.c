#include "audio_assets.h"

#include "assets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLATINUM_SDAT_PATH "data/sound/pl_sound_data.sdat"

static uint8_t *sdat_storage;
static PlatSdat game_sdat;
static int initialized;

int plat_audio_assets_init(void)
{
    size_t size = 0u;
    uint8_t *data;

    if (initialized) return 1;
    data = plat_assets_load_file(PLATINUM_SDAT_PATH, &size);
    if (data == NULL) {
        fprintf(stderr, "[audio] não foi possível localizar %s na ROM fornecida.\n",
                PLATINUM_SDAT_PATH);
        return 0;
    }
    if (plat_sdat_open(&game_sdat, data, size) != 0) {
        fprintf(stderr, "[audio] SDAT inválido ou incompatível (%zu bytes).\n", size);
        free(data);
        return 0;
    }

    sdat_storage = data;
    initialized = 1;
    printf("[audio] SDAT preparado: %u sequências, %u bancos, %u wave archives.\n",
           (unsigned)plat_sdat_count(&game_sdat, PLAT_SDAT_SEQ),
           (unsigned)plat_sdat_count(&game_sdat, PLAT_SDAT_BANK),
           (unsigned)plat_sdat_count(&game_sdat, PLAT_SDAT_WAVARC));
    return 1;
}

void plat_audio_assets_shutdown(void)
{
    free(sdat_storage);
    sdat_storage = NULL;
    memset(&game_sdat, 0, sizeof(game_sdat));
    initialized = 0;
}

int plat_audio_assets_ready(void)
{
    return initialized;
}

const PlatSdat *plat_audio_assets_sdat(void)
{
    return initialized ? &game_sdat : NULL;
}
