#include "audio_data.h"

#include <string.h>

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

static int clamp_int(int value, int low, int high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static const int ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static const int ima_index[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8
};

int plat_swar_open(PlatSwar *swar, PlatAudioBlob blob)
{
    uint32_t count;

    if (swar == NULL) return -1;
    memset(swar, 0, sizeof(*swar));
    if (blob.data == NULL || blob.size < 0x3Cu ||
        memcmp(blob.data, "SWAR", 4u) != 0 ||
        memcmp(blob.data + 0x10u, "DATA", 4u) != 0) return -1;
    count = rd32(blob.data + 0x38u);
    if ((size_t)count > (blob.size - 0x3Cu) / 4u) return -1;
    swar->data = blob.data;
    swar->size = blob.size;
    swar->wave_count = count;
    return 0;
}

int plat_swar_wave(const PlatSwar *swar, uint32_t index, PlatSwav *out)
{
    size_t table_end;
    size_t offset;
    size_t end;
    size_t bytes;
    uint8_t type;

    if (swar == NULL || out == NULL || swar->data == NULL ||
        index >= swar->wave_count) return -1;
    memset(out, 0, sizeof(*out));

    table_end = 0x3Cu + (size_t)swar->wave_count * 4u;
    offset = rd32(swar->data + 0x3Cu + (size_t)index * 4u);
    end = index + 1u < swar->wave_count
        ? rd32(swar->data + 0x3Cu + ((size_t)index + 1u) * 4u)
        : swar->size;
    if (offset < table_end || !range_ok(swar->size, offset, 12u) ||
        end > swar->size || end <= offset + 12u) return -1;

    type = swar->data[offset];
    if (type > PLAT_WAVE_ADPCM) return -1;
    out->wave_type = type;
    out->loop_flag = swar->data[offset + 1u] != 0u;
    out->sample_rate = rd16(swar->data + offset + 2u);
    out->timer_value = rd16(swar->data + offset + 4u);
    out->loop_offset_words = rd16(swar->data + offset + 6u);
    out->nonloop_length_words = rd32(swar->data + offset + 8u);
    if (out->sample_rate == 0u) return -1;
    {
        size_t loop_words = (size_t)out->loop_offset_words;
        size_t nonloop_words = (size_t)out->nonloop_length_words;
        if (nonloop_words > SIZE_MAX / 4u ||
            loop_words > SIZE_MAX / 4u - nonloop_words) return -1;
        bytes = (loop_words + nonloop_words) * 4u;
    }
    if (!range_ok(end, offset + 12u, bytes)) return -1;
    if (type == PLAT_WAVE_ADPCM && bytes < 4u) return -1;
    if (type == PLAT_WAVE_PCM16 && (bytes & 1u) != 0u) return -1;

    out->sample_data = swar->data + offset + 12u;
    out->sample_bytes = bytes;
    return 0;
}

size_t plat_swav_decoded_count(const PlatSwav *wave)
{
    if (wave == NULL || wave->sample_data == NULL) return 0u;
    switch (wave->wave_type) {
    case PLAT_WAVE_PCM8: return wave->sample_bytes;
    case PLAT_WAVE_PCM16: return wave->sample_bytes / 2u;
    case PLAT_WAVE_ADPCM:
        return wave->sample_bytes >= 4u ? (wave->sample_bytes - 4u) * 2u : 0u;
    default: return 0u;
    }
}

size_t plat_swav_decode(const PlatSwav *wave, int16_t *out, size_t capacity)
{
    size_t count;
    size_t i;

    if (wave == NULL || out == NULL || wave->sample_data == NULL) return 0u;
    count = plat_swav_decoded_count(wave);
    if (count > capacity) count = capacity;

    switch (wave->wave_type) {
    case PLAT_WAVE_PCM8:
        for (i = 0u; i < count; i++) {
            int sample = wave->sample_data[i];
            if (sample >= 128) sample -= 256;
            out[i] = (int16_t)(sample * 256);
        }
        return count;
    case PLAT_WAVE_PCM16:
        for (i = 0u; i < count; i++)
            out[i] = (int16_t)rd16(wave->sample_data + i * 2u);
        return count;
    case PLAT_WAVE_ADPCM: {
        int predictor = (int16_t)rd16(wave->sample_data);
        int index = clamp_int(wave->sample_data[2], 0, 88);
        const uint8_t *encoded = wave->sample_data + 4u;

        for (i = 0u; i < count; i++) {
            uint8_t byte = encoded[i >> 1u];
            unsigned nibble = (i & 1u) ? (byte >> 4) & 0x0Fu : byte & 0x0Fu;
            int step = ima_step[index];
            int delta = step >> 3;
            if (nibble & 4u) delta += step;
            if (nibble & 2u) delta += step >> 1;
            if (nibble & 1u) delta += step >> 2;
            predictor += (nibble & 8u) ? -delta : delta;
            predictor = clamp_int(predictor, -32768, 32767);
            index = clamp_int(index + ima_index[nibble], 0, 88);
            out[i] = (int16_t)predictor;
        }
        return count;
    }
    default:
        return 0u;
    }
}

size_t plat_swav_loop_start(const PlatSwav *wave, size_t decoded_count)
{
    size_t start;

    if (wave == NULL) return 0u;
    switch (wave->wave_type) {
    case PLAT_WAVE_PCM8:
        start = (size_t)wave->loop_offset_words * 4u;
        break;
    case PLAT_WAVE_PCM16:
        start = (size_t)wave->loop_offset_words * 2u;
        break;
    case PLAT_WAVE_ADPCM:
        start = wave->loop_offset_words > 0u
            ? ((size_t)wave->loop_offset_words - 1u) * 8u : 0u;
        break;
    default:
        return 0u;
    }
    return start > decoded_count ? decoded_count : start;
}
