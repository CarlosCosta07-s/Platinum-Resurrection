#ifndef PLAT_AUDIO_DATA_H
#define PLAT_AUDIO_DATA_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
} PlatAudioBlob;

typedef enum {
    PLAT_SDAT_SEQ = 0,
    PLAT_SDAT_SEQARC,
    PLAT_SDAT_BANK,
    PLAT_SDAT_WAVARC,
    PLAT_SDAT_PLAYER,
    PLAT_SDAT_GROUP,
    PLAT_SDAT_PLAYER2,
    PLAT_SDAT_STRM,
    PLAT_SDAT_KIND_COUNT
} PlatSdatKind;

/* All SDAT/SWAR/SWAV views borrow their input storage. */
typedef struct {
    const uint8_t *data;
    size_t size;
    const uint8_t *symb;
    size_t symb_size;
    const uint8_t *info;
    size_t info_size;
    const uint8_t *fat;
    size_t fat_size;
    const uint8_t *file;
    size_t file_size;
    uint32_t count[PLAT_SDAT_KIND_COUNT];
    uint32_t info_table[PLAT_SDAT_KIND_COUNT];
    uint32_t symb_table[PLAT_SDAT_KIND_COUNT];
    uint32_t fat_count;
} PlatSdat;

typedef struct {
    uint32_t file_id;
    uint16_t bank;
    uint8_t volume;
    uint8_t channel_pressure;
    uint8_t player_priority;
    uint8_t player_no;
} PlatSdatSeqRecord;

typedef struct {
    uint16_t file_id;
    uint16_t wave_arc[4];
} PlatSdatBankRecord;

typedef struct {
    uint8_t seq_max;
    uint16_t channel_bitmask;
    uint32_t heap_size;
} PlatSdatPlayerRecord;

typedef struct {
    const uint8_t *data;
    size_t size;
    uint32_t wave_count;
} PlatSwar;

typedef enum {
    PLAT_WAVE_PCM8 = 0,
    PLAT_WAVE_PCM16 = 1,
    PLAT_WAVE_ADPCM = 2
} PlatWaveType;

typedef struct {
    uint8_t wave_type;
    uint8_t loop_flag;
    uint16_t sample_rate;
    uint16_t timer_value;
    uint16_t loop_offset_words;
    uint32_t nonloop_length_words;
    const uint8_t *sample_data;
    size_t sample_bytes;
} PlatSwav;

int plat_sdat_open(PlatSdat *sdat, const void *data, size_t size);
uint32_t plat_sdat_count(const PlatSdat *sdat, PlatSdatKind kind);
const char *plat_sdat_name(const PlatSdat *sdat, PlatSdatKind kind, uint32_t index);
long plat_sdat_find(const PlatSdat *sdat, PlatSdatKind kind, const char *name);
int plat_sdat_seq_record(const PlatSdat *sdat, uint32_t index, PlatSdatSeqRecord *out);
int plat_sdat_bank_record(const PlatSdat *sdat, uint32_t index, PlatSdatBankRecord *out);
int plat_sdat_player_record(const PlatSdat *sdat, uint32_t index, PlatSdatPlayerRecord *out);
int plat_sdat_wavarc_file_id(const PlatSdat *sdat, uint32_t index, uint32_t *out_file_id);
int plat_sdat_raw_file(const PlatSdat *sdat, uint32_t file_id, PlatAudioBlob *out);

int plat_swar_open(PlatSwar *swar, PlatAudioBlob blob);
int plat_swar_wave(const PlatSwar *swar, uint32_t index, PlatSwav *out);
size_t plat_swav_decoded_count(const PlatSwav *wave);
size_t plat_swav_decode(const PlatSwav *wave, int16_t *out, size_t capacity);
size_t plat_swav_loop_start(const PlatSwav *wave, size_t decoded_count);

#endif
