#include "audio_bank.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void put_entry(uint8_t *data, unsigned index, unsigned type, unsigned offset)
{
    put32(data + 0x3Cu + index * 4u, (offset << 8) | type);
}

static void put_region(uint8_t *data, size_t offset, uint16_t wave,
                       uint16_t arc, uint8_t base_note, uint8_t pan)
{
    put16(data + offset, wave);
    put16(data + offset + 2u, arc);
    data[offset + 4u] = base_note;
    data[offset + 5u] = 10u;
    data[offset + 6u] = 20u;
    data[offset + 7u] = 80u;
    data[offset + 8u] = 30u;
    data[offset + 9u] = pan;
}

static void build_bank(uint8_t *data, size_t size)
{
    assert(size >= 0xD0u);
    memset(data, 0, size);
    memcpy(data, "SBNK", 4u);
    put32(data + 8u, (uint32_t)size);
    put16(data + 0x0Cu, 0x10u);
    put16(data + 0x0Eu, 1u);
    memcpy(data + 0x10u, "DATA", 4u);
    put32(data + 0x14u, (uint32_t)(size - 0x10u));
    put32(data + 0x38u, 5u);

    put_entry(data, 0u, 1u, 0x50u);
    put_entry(data, 1u, 2u, 0x5Au);
    put_entry(data, 2u, 3u, 0x64u);
    put_entry(data, 3u, 16u, 0x6Eu);
    put_entry(data, 4u, 17u, 0xA0u);

    put_region(data, 0x50u, 7u, 2u, 60u, 64u);
    put_region(data, 0x5Au, 3u, 0u, 60u, 32u);
    put_region(data, 0x64u, 4u, 0u, 60u, 96u);

    data[0x6Eu] = 40u;
    data[0x6Fu] = 42u;
    for (unsigned i = 0u; i < 3u; i++) {
        put16(data + 0x70u + i * 12u, 1u);
        put_region(data, 0x72u + i * 12u, (uint16_t)(10u + i),
                   1u, 48u, (uint8_t)(50u + i));
    }

    data[0xA0u] = 40u;
    data[0xA1u] = 0u;
    data[0xA2u] = 60u;
    data[0xA3u] = 80u;
    put_region(data, 0xAAu, 20u, 3u, 64u, 70u);
    put_region(data, 0xB6u, 21u, 3u, 64u, 71u);
    put_region(data, 0xC2u, 22u, 3u, 64u, 72u);
}

static void test_single_region(void)
{
    uint8_t data[0xD0];
    PlatSbnk bank;
    PlatSbnkRegion region;

    build_bank(data, sizeof(data));
    assert(plat_sbnk_open(&bank, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sbnk_instrument_count(&bank) == 5u);
    assert(plat_sbnk_instrument_type(&bank, 0u) == 1);
    assert(plat_sbnk_resolve(&bank, 0, 60, &region) == 0);
    assert(region.kind == PLAT_SBNK_REGION_WAVE);
    assert(region.wave_id == 7u && region.wave_arc == 2u);
    assert(region.base_note == 60u && region.attack == 10u &&
           region.decay == 20u && region.sustain == 80u &&
           region.release == 30u && region.pan == 64u);

    assert(plat_sbnk_resolve(&bank, 1, 60, &region) == 0);
    assert(region.kind == PLAT_SBNK_REGION_PSG_SQUARE && region.duty == 3u);
    assert(region.wave_id == 0u && region.wave_arc == 0u);

    assert(plat_sbnk_resolve(&bank, 2, 60, &region) == 0);
    assert(region.kind == PLAT_SBNK_REGION_PSG_NOISE);
}

static void test_ranges(void)
{
    uint8_t data[0xD0];
    PlatSbnk bank;
    PlatSbnkRegion region;

    build_bank(data, sizeof(data));
    assert(plat_sbnk_open(&bank, (PlatAudioBlob){data, sizeof(data)}) == 0);

    assert(plat_sbnk_resolve(&bank, 3, 41, &region) == 0);
    assert(region.wave_id == 11u && region.pan == 51u);
    assert(plat_sbnk_resolve(&bank, 3, 20, &region) == 0);
    assert(region.wave_id == 10u);
    assert(plat_sbnk_resolve(&bank, 3, 100, &region) == 0);
    assert(region.wave_id == 12u);

    assert(plat_sbnk_resolve(&bank, 4, 50, &region) == 0);
    assert(region.wave_id == 21u && region.pan == 71u);
    assert(plat_sbnk_resolve(&bank, 4, 100, &region) == 0);
    assert(region.wave_id == 22u);
}

static void test_invalid(void)
{
    uint8_t data[0xD0];
    PlatSbnk bank;
    PlatSbnkRegion region;

    build_bank(data, sizeof(data));
    assert(plat_sbnk_open(&bank, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sbnk_resolve(&bank, -1, 60, &region) != 0);
    assert(plat_sbnk_resolve(&bank, 0, 128, &region) != 0);
    assert(plat_sbnk_resolve(&bank, 9, 60, &region) != 0);

    put32(data + 0x3Cu, (0xFF00u << 8) | 1u);
    assert(plat_sbnk_open(&bank, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sbnk_resolve(&bank, 0, 60, &region) != 0);

    build_bank(data, sizeof(data));
    data[0xA0u] = 0u;
    data[0xA1u] = 0u;
    data[0xA2u] = 0u;
    data[0xA3u] = 0u;
    data[0xA4u] = 0u;
    data[0xA5u] = 0u;
    data[0xA6u] = 0u;
    data[0xA7u] = 0u;
    assert(plat_sbnk_open(&bank, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sbnk_resolve(&bank, 4, 60, &region) != 0);
}

int main(void)
{
    test_single_region();
    test_ranges();
    test_invalid();
    puts("native SBNK instrument region tests: PASS");
    return 0;
}
