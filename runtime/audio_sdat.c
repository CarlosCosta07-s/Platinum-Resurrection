#include "audio_data.h"

#include <string.h>

#define SDAT_HEADER_SIZE 0x40u
#define SDAT_BLOCK_TABLE 0x10u
#define SDAT_INFO_TABLES 8u
#define SDAT_FAT_ENTRIES 0x0Cu
#define SDAT_FAT_ENTRY_SIZE 16u

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int range_ok(size_t total, size_t offset, size_t length)
{
    return offset <= total && length <= total - offset;
}

static int open_block(const uint8_t *data, size_t size, uint32_t offset,
                      const char magic[4], const uint8_t **out, size_t *out_size)
{
    uint32_t block_size;

    if (!range_ok(size, offset, 8u) || memcmp(data + offset, magic, 4u) != 0)
        return -1;
    block_size = rd32(data + offset + 4u);
    if (block_size < 8u || !range_ok(size, offset, block_size)) return -1;
    *out = data + offset;
    *out_size = block_size;
    return 0;
}

static int table_count(const uint8_t *block, size_t block_size,
                       uint32_t offset, uint32_t *count)
{
    size_t remaining;

    if (offset == 0u) {
        *count = 0u;
        return 1;
    }
    if (!range_ok(block_size, offset, 4u)) return 0;
    remaining = block_size - (size_t)offset - 4u;
    *count = rd32(block + offset);
    return (size_t)*count <= remaining / 4u;
}

int plat_sdat_open(PlatSdat *sdat, const void *image, size_t image_size)
{
    static const char *const magic[4] = { "SYMB", "INFO", "FAT ", "FILE" };
    const uint8_t *data = (const uint8_t *)image;
    const uint8_t *blocks[4] = { NULL, NULL, NULL, NULL };
    size_t sizes[4] = { 0u, 0u, 0u, 0u };
    uint32_t file_size;
    uint16_t block_count;
    unsigned i;

    if (sdat == NULL) return -1;
    memset(sdat, 0, sizeof(*sdat));
    if (data == NULL || image_size < SDAT_HEADER_SIZE ||
        memcmp(data, "SDAT", 4u) != 0) return -1;

    file_size = rd32(data + 8u);
    block_count = rd16(data + 0x0Eu);
    if (file_size < SDAT_HEADER_SIZE || file_size > image_size ||
        block_count < 3u || block_count > 4u) return -1;

    for (i = 0u; i < 4u; i++) {
        uint32_t offset = rd32(data + SDAT_BLOCK_TABLE + i * 8u);
        uint32_t advertised_size = rd32(data + SDAT_BLOCK_TABLE + i * 8u + 4u);

        if (offset == 0u) {
            if (i != 0u) return -1;
            continue;
        }
        if (open_block(data, file_size, offset, magic[i], &blocks[i], &sizes[i]) != 0)
            return -1;
        if (advertised_size != 0u && sizes[i] > advertised_size) return -1;
    }

    if (blocks[1] == NULL || blocks[2] == NULL || blocks[3] == NULL ||
        sizes[1] < SDAT_INFO_TABLES + PLAT_SDAT_KIND_COUNT * 4u ||
        sizes[2] < SDAT_FAT_ENTRIES) return -1;

    sdat->data = data;
    sdat->size = file_size;
    sdat->symb = blocks[0];
    sdat->symb_size = sizes[0];
    sdat->info = blocks[1];
    sdat->info_size = sizes[1];
    sdat->fat = blocks[2];
    sdat->fat_size = sizes[2];
    sdat->file = blocks[3];
    sdat->file_size = sizes[3];

    sdat->fat_count = rd32(sdat->fat + 8u);
    if ((size_t)sdat->fat_count >
        (sdat->fat_size - SDAT_FAT_ENTRIES) / SDAT_FAT_ENTRY_SIZE) {
        memset(sdat, 0, sizeof(*sdat));
        return -1;
    }

    for (i = 0u; i < PLAT_SDAT_KIND_COUNT; i++) {
        uint32_t offset = rd32(sdat->info + SDAT_INFO_TABLES + i * 4u);
        uint32_t count = 0u;

        if (!table_count(sdat->info, sdat->info_size, offset, &count)) {
            memset(sdat, 0, sizeof(*sdat));
            return -1;
        }
        sdat->info_table[i] = offset;
        sdat->count[i] = count;

        if (sdat->symb != NULL) {
            uint32_t sym_offset;
            uint32_t sym_count = 0u;

            if (sdat->symb_size < SDAT_INFO_TABLES + PLAT_SDAT_KIND_COUNT * 4u) {
                memset(sdat, 0, sizeof(*sdat));
                return -1;
            }
            sym_offset = rd32(sdat->symb + SDAT_INFO_TABLES + i * 4u);
            if (!table_count(sdat->symb, sdat->symb_size, sym_offset, &sym_count)) {
                memset(sdat, 0, sizeof(*sdat));
                return -1;
            }
            if (sym_offset != 0u && sym_count == count)
                sdat->symb_table[i] = sym_offset;
        }
    }
    return 0;
}

uint32_t plat_sdat_count(const PlatSdat *sdat, PlatSdatKind kind)
{
    if (sdat == NULL || (unsigned)kind >= PLAT_SDAT_KIND_COUNT) return 0u;
    return sdat->count[kind];
}

const char *plat_sdat_name(const PlatSdat *sdat, PlatSdatKind kind, uint32_t index)
{
    uint32_t table;
    uint32_t offset;
    const uint8_t *name;

    if (sdat == NULL || sdat->symb == NULL ||
        (unsigned)kind >= PLAT_SDAT_KIND_COUNT || index >= sdat->count[kind])
        return NULL;
    table = sdat->symb_table[kind];
    if (table == 0u) return NULL;
    offset = rd32(sdat->symb + table + 4u + index * 4u);
    if (offset == 0u || (size_t)offset >= sdat->symb_size) return NULL;
    name = sdat->symb + offset;
    return memchr(name, '\0', sdat->symb_size - offset) ? (const char *)name : NULL;
}

long plat_sdat_find(const PlatSdat *sdat, PlatSdatKind kind, const char *name)
{
    uint32_t i;

    if (name == NULL) return -1;
    for (i = 0u; i < plat_sdat_count(sdat, kind); i++) {
        const char *candidate = plat_sdat_name(sdat, kind, i);
        if (candidate != NULL && strcmp(candidate, name) == 0) return (long)i;
    }
    return -1;
}

static uint32_t record_offset(const PlatSdat *sdat, PlatSdatKind kind,
                              uint32_t index, size_t required)
{
    uint32_t table;
    uint32_t offset;

    if (sdat == NULL || (unsigned)kind >= PLAT_SDAT_KIND_COUNT ||
        index >= sdat->count[kind]) return 0u;
    table = sdat->info_table[kind];
    if (table == 0u) return 0u;
    offset = rd32(sdat->info + table + 4u + index * 4u);
    return offset != 0u && range_ok(sdat->info_size, offset, required) ? offset : 0u;
}

int plat_sdat_seq_record(const PlatSdat *sdat, uint32_t index, PlatSdatSeqRecord *out)
{
    uint32_t p = record_offset(sdat, PLAT_SDAT_SEQ, index, 10u);
    if (out == NULL || p == 0u) return -1;
    out->file_id = rd32(sdat->info + p);
    out->bank = rd16(sdat->info + p + 4u);
    out->volume = sdat->info[p + 6u];
    out->channel_pressure = sdat->info[p + 7u];
    out->player_priority = sdat->info[p + 8u];
    out->player_no = sdat->info[p + 9u];
    return 0;
}

int plat_sdat_bank_record(const PlatSdat *sdat, uint32_t index, PlatSdatBankRecord *out)
{
    uint32_t p = record_offset(sdat, PLAT_SDAT_BANK, index, 12u);
    unsigned i;
    if (out == NULL || p == 0u) return -1;
    out->file_id = rd16(sdat->info + p);
    for (i = 0u; i < 4u; i++)
        out->wave_arc[i] = rd16(sdat->info + p + 4u + i * 2u);
    return 0;
}

int plat_sdat_player_record(const PlatSdat *sdat, uint32_t index, PlatSdatPlayerRecord *out)
{
    uint32_t p = record_offset(sdat, PLAT_SDAT_PLAYER, index, 8u);
    if (out == NULL || p == 0u) return -1;
    out->seq_max = sdat->info[p];
    out->channel_bitmask = rd16(sdat->info + p + 2u);
    out->heap_size = rd32(sdat->info + p + 4u);
    return 0;
}

int plat_sdat_wavarc_file_id(const PlatSdat *sdat, uint32_t index, uint32_t *out_file_id)
{
    uint32_t p = record_offset(sdat, PLAT_SDAT_WAVARC, index, 4u);
    if (out_file_id == NULL || p == 0u) return -1;
    *out_file_id = rd32(sdat->info + p);
    return 0;
}

int plat_sdat_raw_file(const PlatSdat *sdat, uint32_t file_id, PlatAudioBlob *out)
{
    size_t entry;
    size_t file_start;
    size_t file_end;
    uint32_t offset;
    uint32_t length;

    if (sdat == NULL || out == NULL || sdat->file == NULL ||
        file_id >= sdat->fat_count) return -1;
    entry = SDAT_FAT_ENTRIES + (size_t)file_id * SDAT_FAT_ENTRY_SIZE;
    offset = rd32(sdat->fat + entry);
    length = rd32(sdat->fat + entry + 4u);
    file_start = (size_t)(sdat->file - sdat->data);
    file_end = file_start + sdat->file_size;
    if (length == 0u || offset < file_start + 8u ||
        !range_ok(file_end, offset, length)) return -1;
    out->data = sdat->data + offset;
    out->size = length;
    return 0;
}
