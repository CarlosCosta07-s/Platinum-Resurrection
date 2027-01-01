#include "audio_bank.h"

#include <string.h>

#define SBNK_HEADER_SIZE 0x10u
#define SBNK_DATA_HEADER_SIZE 8u
#define SBNK_INSTRUMENT_COUNT 0x38u
#define SBNK_INSTRUMENT_TABLE 0x3Cu
#define SBNK_REGION_SIZE 10u
#define SBNK_SPLIT_COUNT 8u
#define SBNK_REGION_ENTRY_SIZE 12u

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int range_ok(size_t total, size_t offset, size_t length)
{
    return offset <= total && length <= total - offset;
}

static uint32_t instrument_entry(const PlatSbnk *bank, uint32_t program)
{
    return read_u32(bank->data + SBNK_INSTRUMENT_TABLE + (size_t)program * 4u);
}

int plat_sbnk_open(PlatSbnk *bank, PlatAudioBlob blob)
{
    uint32_t declared_size;
    uint16_t header_size;
    uint16_t section_count;
    uint32_t data_size;
    size_t data_start;
    size_t data_end;

    if (bank == NULL) return -1;
    memset(bank, 0, sizeof(*bank));
    if (blob.data == NULL || blob.size < SBNK_INSTRUMENT_TABLE ||
        memcmp(blob.data, "SBNK", 4u) != 0) return -1;

    declared_size = read_u32(blob.data + 8u);
    header_size = read_u16(blob.data + 0x0Cu);
    section_count = read_u16(blob.data + 0x0Eu);
    if (declared_size < SBNK_INSTRUMENT_TABLE ||
        declared_size > blob.size || header_size < SBNK_HEADER_SIZE ||
        section_count != 1u ||
        !range_ok(declared_size, header_size, SBNK_DATA_HEADER_SIZE))
        return -1;

    data_start = header_size;
    if (memcmp(blob.data + data_start, "DATA", 4u) != 0) return -1;
    data_size = read_u32(blob.data + data_start + 4u);
    if (data_size < SBNK_INSTRUMENT_TABLE - data_start ||
        !range_ok(declared_size, data_start, data_size)) return -1;
    data_end = data_start + data_size;

    if (!range_ok(data_end, SBNK_INSTRUMENT_COUNT, 4u) ||
        !range_ok(data_end, SBNK_INSTRUMENT_TABLE, 0u))
        return -1;

    bank->instrument_count = read_u32(blob.data + SBNK_INSTRUMENT_COUNT);
    if ((size_t)bank->instrument_count >
        (data_end - SBNK_INSTRUMENT_TABLE) / 4u) {
        memset(bank, 0, sizeof(*bank));
        return -1;
    }

    bank->data = blob.data;
    bank->size = declared_size;
    bank->data_start = data_start;
    bank->data_end = data_end;
    return 0;
}

uint32_t plat_sbnk_instrument_count(const PlatSbnk *bank)
{
    return bank == NULL ? 0u : bank->instrument_count;
}

int plat_sbnk_instrument_type(const PlatSbnk *bank, uint32_t program)
{
    uint32_t entry;
    if (bank == NULL || bank->data == NULL ||
        program >= bank->instrument_count) return -1;
    entry = instrument_entry(bank, program);
    return (int)(entry & 0xFFu);
}

static int parse_region(const PlatSbnk *bank, size_t offset, PlatSbnkRegion *out)
{
    if (offset < bank->data_start ||
        !range_ok(bank->data_end, offset, SBNK_REGION_SIZE)) return -1;

    out->kind = PLAT_SBNK_REGION_WAVE;
    out->wave_id = read_u16(bank->data + offset);
    out->wave_arc = read_u16(bank->data + offset + 2u);
    out->base_note = bank->data[offset + 4u];
    out->attack = bank->data[offset + 5u];
    out->decay = bank->data[offset + 6u];
    out->sustain = bank->data[offset + 7u];
    out->release = bank->data[offset + 8u];
    out->pan = bank->data[offset + 9u];
    out->duty = 0u;
    return 0;
}

int plat_sbnk_resolve(const PlatSbnk *bank, int program, int played_note,
                      PlatSbnkRegion *region)
{
    uint32_t entry;
    uint32_t type;
    size_t offset;

    if (region == NULL) return -1;
    memset(region, 0, sizeof(*region));
    if (bank == NULL || bank->data == NULL || program < 0 ||
        (uint32_t)program >= bank->instrument_count ||
        played_note < 0 || played_note > 127) return -1;

    entry = instrument_entry(bank, (uint32_t)program);
    type = entry & 0xFFu;
    offset = (size_t)((entry >> 8) & 0xFFFFu);

    if (type == 1u || type == 2u || type == 3u) {
        if (parse_region(bank, offset, region) != 0) return -1;
        if (type == 2u) {
            region->duty = (uint8_t)(region->wave_id & 7u);
            region->wave_id = 0u;
            region->wave_arc = 0u;
            region->kind = PLAT_SBNK_REGION_PSG_SQUARE;
        } else if (type == 3u) {
            region->wave_id = 0u;
            region->wave_arc = 0u;
            region->kind = PLAT_SBNK_REGION_PSG_NOISE;
        }
        return 0;
    }

    if (type == 16u) {
        uint8_t low_note;
        uint8_t high_note;
        size_t region_count;
        size_t selected;
        size_t record_offset;

        if (offset < bank->data_start ||
            !range_ok(bank->data_end, offset, 2u)) return -1;
        low_note = bank->data[offset];
        high_note = bank->data[offset + 1u];
        if (high_note < low_note) return -1;
        region_count = (size_t)high_note - (size_t)low_note + 1u;
        if (region_count > (bank->data_end - (offset + 2u)) /
                           SBNK_REGION_ENTRY_SIZE) return -1;
        selected = (size_t)played_note <= low_note ? 0u :
            (size_t)played_note >= high_note ? region_count - 1u :
            (size_t)played_note - low_note;
        record_offset = offset + 2u + selected * SBNK_REGION_ENTRY_SIZE + 2u;
        return parse_region(bank, record_offset, region);
    }

    if (type == 17u) {
        uint8_t splits[SBNK_SPLIT_COUNT];
        size_t count = 0u;
        size_t selected = 0u;
        size_t i;
        int found = 0;
        size_t record_offset;

        if (offset < bank->data_start ||
            !range_ok(bank->data_end, offset, SBNK_SPLIT_COUNT)) return -1;
        memcpy(splits, bank->data + offset, sizeof(splits));
        for (i = 0u; i < SBNK_SPLIT_COUNT; i++) {
            if (splits[i] == 0u) continue;
            count++;
            if (!found && played_note <= splits[i]) {
                selected = count - 1u;
                found = 1;
            }
        }
        if (count == 0u ||
            count > (bank->data_end - (offset + SBNK_SPLIT_COUNT)) /
                    SBNK_REGION_ENTRY_SIZE) return -1;
        if (!found) selected = count - 1u;
        record_offset = offset + SBNK_SPLIT_COUNT +
                        selected * SBNK_REGION_ENTRY_SIZE + 2u;
        return parse_region(bank, record_offset, region);
    }

    /* Empty, unsupported legacy, and unrecognised instrument types. */
    return -1;
}
