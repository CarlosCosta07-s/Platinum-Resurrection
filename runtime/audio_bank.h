#ifndef PLAT_AUDIO_BANK_H
#define PLAT_AUDIO_BANK_H

#include "audio_data.h"

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t data_start;
    size_t data_end;
    uint32_t instrument_count;
} PlatSbnk;

typedef enum {
    PLAT_SBNK_REGION_WAVE = 0,
    PLAT_SBNK_REGION_PSG_SQUARE,
    PLAT_SBNK_REGION_PSG_NOISE
} PlatSbnkRegionKind;

typedef struct {
    PlatSbnkRegionKind kind;
    uint16_t wave_id;
    uint16_t wave_arc;
    uint8_t base_note;
    uint8_t attack;
    uint8_t decay;
    uint8_t sustain;
    uint8_t release;
    uint8_t pan;
    uint8_t duty;
} PlatSbnkRegion;

int plat_sbnk_open(PlatSbnk *bank, PlatAudioBlob blob);
uint32_t plat_sbnk_instrument_count(const PlatSbnk *bank);
int plat_sbnk_instrument_type(const PlatSbnk *bank, uint32_t program);
int plat_sbnk_resolve(const PlatSbnk *bank, int program, int played_note,
                      PlatSbnkRegion *region);

#endif
