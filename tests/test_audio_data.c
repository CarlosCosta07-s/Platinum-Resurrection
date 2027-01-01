#include "audio_data.h"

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

static void build_sdat(uint8_t *data, size_t size)
{
    uint8_t *info;
    uint8_t *fat;

    assert(size >= 0x15Cu);
    memset(data, 0, size);
    memcpy(data, "SDAT", 4u);
    put32(data + 8u, 0x15Cu);
    put16(data + 0x0Eu, 3u);
    put32(data + 0x18u, 0x40u);
    put32(data + 0x1Cu, 0xB0u);
    put32(data + 0x20u, 0xF0u);
    put32(data + 0x24u, 0x2Cu);
    put32(data + 0x28u, 0x11Cu);
    put32(data + 0x2Cu, 0x40u);

    info = data + 0x40u;
    memcpy(info, "INFO", 4u);
    put32(info + 4u, 0xB0u);
    put32(info + 8u, 0x30u);
    put32(info + 16u, 0x40u);
    put32(info + 20u, 0x50u);
    put32(info + 24u, 0x60u);
    put32(info + 0x30u, 1u);
    put32(info + 0x34u, 0x70u);
    put32(info + 0x40u, 1u);
    put32(info + 0x44u, 0x7Cu);
    put32(info + 0x50u, 1u);
    put32(info + 0x54u, 0x88u);
    put32(info + 0x60u, 1u);
    put32(info + 0x64u, 0x8Cu);

    put32(info + 0x70u, 0u);
    put16(info + 0x74u, 0u);
    info[0x76u] = 127u;
    info[0x77u] = 64u;
    info[0x78u] = 90u;
    info[0x79u] = 2u;
    put16(info + 0x7Cu, 1u);
    put16(info + 0x80u, 0u);
    put16(info + 0x82u, 2u);
    put16(info + 0x84u, 3u);
    put16(info + 0x86u, 4u);
    put32(info + 0x88u, 1u);
    info[0x8Cu] = 8u;
    put16(info + 0x8Eu, 0xA55Au);
    put32(info + 0x90u, 0x2000u);

    fat = data + 0xF0u;
    memcpy(fat, "FAT ", 4u);
    put32(fat + 4u, 0x2Cu);
    put32(fat + 8u, 2u);
    put32(fat + 0x0Cu, 0x124u);
    put32(fat + 0x10u, 0x0Cu);
    put32(fat + 0x1Cu, 0x130u);
    put32(fat + 0x20u, 0x20u);
    memcpy(data + 0x11Cu, "FILE", 4u);
    put32(data + 0x120u, 0x40u);
    memcpy(data + 0x124u, "SSEQ_TEST!", 10u);
    memcpy(data + 0x130u, "SWAR_TEST_DATA_FOR_AUDIO", 24u);
}

static void test_sdat(void)
{
    uint8_t image[0x15C];
    PlatSdat sdat;
    PlatSdatSeqRecord seq;
    PlatSdatBankRecord bank;
    PlatSdatPlayerRecord player;
    PlatAudioBlob file;
    uint32_t wavarc_file;

    build_sdat(image, sizeof(image));
    assert(plat_sdat_open(&sdat, image, sizeof(image)) == 0);
    assert(plat_sdat_count(&sdat, PLAT_SDAT_SEQ) == 1u);
    assert(plat_sdat_count(&sdat, PLAT_SDAT_BANK) == 1u);
    assert(plat_sdat_count(&sdat, PLAT_SDAT_WAVARC) == 1u);
    assert(plat_sdat_count(&sdat, PLAT_SDAT_PLAYER) == 1u);
    assert(plat_sdat_seq_record(&sdat, 0u, &seq) == 0);
    assert(seq.file_id == 0u && seq.bank == 0u && seq.volume == 127u);
    assert(seq.channel_pressure == 64u && seq.player_priority == 90u && seq.player_no == 2u);
    assert(plat_sdat_bank_record(&sdat, 0u, &bank) == 0);
    assert(bank.file_id == 1u && bank.wave_arc[1] == 2u && bank.wave_arc[3] == 4u);
    assert(plat_sdat_wavarc_file_id(&sdat, 0u, &wavarc_file) == 0 && wavarc_file == 1u);
    assert(plat_sdat_player_record(&sdat, 0u, &player) == 0);
    assert(player.seq_max == 8u && player.channel_bitmask == 0xA55Au &&
           player.heap_size == 0x2000u);
    assert(plat_sdat_raw_file(&sdat, 0u, &file) == 0);
    assert(file.size == 0x0Cu && memcmp(file.data, "SSEQ_TEST!", 10u) == 0);
    assert(plat_sdat_raw_file(&sdat, 1u, &file) == 0);
    assert(file.size == 0x20u && memcmp(file.data, "SWAR_TEST_DATA", 14u) == 0);
    assert(plat_sdat_raw_file(&sdat, 2u, &file) != 0);

    /* FAT entries may not expose the FILE header or escape the FILE block. */
    {
        uint8_t malformed[sizeof(image)];
        memcpy(malformed, image, sizeof(image));
        put32(malformed + 0xF0u + 0x0Cu, 0x11Cu);
        assert(plat_sdat_open(&sdat, malformed, sizeof(malformed)) == 0);
        assert(plat_sdat_raw_file(&sdat, 0u, &file) != 0);
        memcpy(malformed, image, sizeof(image));
        put32(malformed + 0xF0u + 0x0Cu, 0x158u);
        put32(malformed + 0xF0u + 0x10u, 0x20u);
        assert(plat_sdat_open(&sdat, malformed, sizeof(malformed)) == 0);
        assert(plat_sdat_raw_file(&sdat, 0u, &file) != 0);
    }

    image[0x20u] = 0xFFu;
    assert(plat_sdat_open(&sdat, image, sizeof(image)) != 0);
    assert(plat_sdat_count(&sdat, PLAT_SDAT_SEQ) == 0u);
}

static void build_swar(uint8_t *data, uint8_t type)
{
    memset(data, 0, 0x54u);
    memcpy(data, "SWAR", 4u);
    memcpy(data + 0x10u, "DATA", 4u);
    put32(data + 0x38u, 1u);
    put32(data + 0x3Cu, 0x40u);
    data[0x40u] = type;
    data[0x41u] = 1u;
    put16(data + 0x42u, 22050u);
    put16(data + 0x44u, 0x1234u);
    put16(data + 0x46u, 1u);
    put32(data + 0x48u, 1u);
}

static void test_pcm8(void)
{
    uint8_t data[0x54];
    PlatSwar swar;
    PlatSwav wave;
    int16_t decoded[8];

    build_swar(data, PLAT_WAVE_PCM8);
    data[0x4Cu] = 0x80u;
    data[0x4Du] = 0x00u;
    data[0x4Eu] = 0x7Fu;
    data[0x4Fu] = 0xFFu;
    data[0x50u] = 0x40u;
    data[0x51u] = 0xC0u;
    data[0x52u] = 0x01u;
    data[0x53u] = 0xFEu;
    assert(plat_swar_open(&swar, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_swar_wave(&swar, 0u, &wave) == 0);
    assert(wave.sample_rate == 22050u && wave.sample_bytes == 8u && wave.loop_flag);
    assert(plat_swav_decode(&wave, decoded, 8u) == 8u);
    assert(decoded[0] == INT16_MIN && decoded[1] == 0 && decoded[2] == 32512);
    assert(decoded[3] == -256 && decoded[4] == 16384 && decoded[5] == -16384);
    assert(plat_swav_loop_start(&wave, 8u) == 4u);
}

static void test_pcm16(void)
{
    uint8_t data[0x54];
    PlatSwar swar;
    PlatSwav wave;
    int16_t decoded[4];

    build_swar(data, PLAT_WAVE_PCM16);
    put16(data + 0x4Cu, 0x8000u);
    put16(data + 0x4Eu, 0x7FFFu);
    put16(data + 0x50u, 1u);
    put16(data + 0x52u, 0xFFFFu);
    put16(data + 0x46u, 0u);
    put32(data + 0x48u, 2u);
    assert(plat_swar_open(&swar, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_swar_wave(&swar, 0u, &wave) == 0);
    assert(plat_swav_decode(&wave, decoded, 4u) == 4u);
    assert(decoded[0] == INT16_MIN && decoded[1] == INT16_MAX);
    assert(decoded[2] == 1 && decoded[3] == -1);
    assert(plat_swav_loop_start(&wave, 4u) == 0u);
}

static void test_adpcm(void)
{
    uint8_t data[0x54];
    PlatSwar swar;
    PlatSwav wave;
    int16_t decoded[8];

    build_swar(data, PLAT_WAVE_ADPCM);
    put16(data + 0x46u, 1u);
    put32(data + 0x48u, 1u);
    put16(data + 0x4Cu, 0u);
    data[0x4Eu] = 0u;
    data[0x50u] = 0x11u;
    data[0x51u] = 0x11u;
    data[0x52u] = 0x11u;
    data[0x53u] = 0x11u;
    assert(plat_swar_open(&swar, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_swar_wave(&swar, 0u, &wave) == 0);
    assert(plat_swav_decoded_count(&wave) == 8u);
    assert(plat_swav_decode(&wave, decoded, 8u) == 8u);
    for (unsigned i = 0u; i < 8u; i++) assert(decoded[i] == (int16_t)(i + 1u));
    assert(plat_swav_loop_start(&wave, 8u) == 0u);
}

int main(void)
{
    uint8_t bad[0x54];
    PlatSwar swar;

    test_sdat();
    test_pcm8();
    test_pcm16();
    test_adpcm();
    build_swar(bad, PLAT_WAVE_PCM8);
    put32(bad + 0x3Cu, 0xFFFFFFF0u);
    assert(plat_swar_open(&swar, (PlatAudioBlob){bad, sizeof(bad)}) == 0);
    {
        PlatSwav wave;
        assert(plat_swar_wave(&swar, 0u, &wave) != 0);
    }
    puts("native SDAT/SWAR/SWAV parser and decoder tests: PASS");
    return 0;
}
