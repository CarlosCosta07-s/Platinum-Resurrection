#include "audio_sseq.h"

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

static void build_sseq(uint8_t *data, size_t size)
{
    assert(size >= 0x30u);
    memset(data, 0, size);
    memcpy(data, "SSEQ", 4u);
    put32(data + 8u, 0x30u);
    put16(data + 0x0Cu, 0x10u);
    put16(data + 0x0Eu, 1u);
    memcpy(data + 0x10u, "DATA", 4u);
    put32(data + 0x14u, 0x20u);
    put32(data + 0x18u, 0x1Cu);

    data[0x1Cu] = 0xFEu;
    put16(data + 0x1Du, 0x0003u);
    data[0x1Fu] = 0x93u;
    data[0x20u] = 1u;
    data[0x21u] = 0x28u;
    data[0x22u] = 0u;
    data[0x23u] = 0u;

    data[0x24u] = 60u;
    data[0x25u] = 100u;
    data[0x26u] = 0x10u;
    data[0x27u] = 0xFFu;

    data[0x28u] = 0x80u;
    data[0x29u] = 5u;
    data[0x2Au] = 0x81u;
    data[0x2Bu] = 2u;
    data[0x2Cu] = 0xE1u;
    data[0x2Du] = 120u;
    data[0x2Eu] = 0u;
    data[0x2Fu] = 0xFFu;
}

static void test_track_header(void)
{
    uint8_t data[0x30];
    PlatSseq sequence;
    PlatSseqTrackStart tracks[4];
    uint16_t mask = 0u;

    build_sseq(data, sizeof(data));
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(sequence.data_offset == 0x1Cu && sequence.data_end == 0x30u);
    assert(plat_sseq_track_starts(&sequence, tracks, 4u, &mask) == 2);
    assert(mask == 0x0003u);
    assert(tracks[0].track_no == 1u && tracks[0].offset == 0x28u);
    assert(tracks[1].track_no == 0u && tracks[1].offset == 0x24u);
}

static void test_events(void)
{
    uint8_t data[0x30];
    PlatSseq sequence;
    PlatSseqEvent event;

    build_sseq(data, sizeof(data));
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);

    assert(plat_sseq_decode_event(&sequence, 0x24u, &event) == 0);
    assert(event.type == PLAT_SSEQ_EVENT_NOTE && event.note == 60u &&
           event.velocity == 100u && event.duration == 16u && event.end == 0x27u);

    assert(plat_sseq_decode_event(&sequence, 0x28u, &event) == 0);
    assert(event.type == PLAT_SSEQ_EVENT_REST && event.duration == 5u);
    assert(plat_sseq_decode_event(&sequence, 0x2Au, &event) == 0);
    assert(event.type == PLAT_SSEQ_EVENT_PROGRAM && event.value == 2);
    assert(plat_sseq_decode_event(&sequence, 0x2Cu, &event) == 0);
    assert(event.type == PLAT_SSEQ_EVENT_TEMPO && event.value == 120);
    assert(plat_sseq_decode_event(&sequence, 0x2Fu, &event) == 0);
    assert(event.type == PLAT_SSEQ_EVENT_END);
}

static void test_rejects_malformed(void)
{
    uint8_t data[0x30];
    PlatSseq sequence;
    PlatSseqEvent event;

    build_sseq(data, sizeof(data));
    data[0x21u] = 0xF0u;
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sseq_decode_event(&sequence, 0x1Fu, &event) != 0);

    build_sseq(data, sizeof(data));
    data[0x24u] = 60u;
    data[0x25u] = 100u;
    data[0x26u] = 0x80u;
    data[0x27u] = 0x80u;
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sseq_decode_event(&sequence, 0x24u, &event) != 0);

    build_sseq(data, sizeof(data));
    put32(data + 0x18u, 0xFFFFFFF0u);
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) != 0);
}

int main(void)
{
    test_track_header();
    test_events();
    test_rejects_malformed();
    puts("native SSEQ header and event decoder tests: PASS");
    return 0;
}
