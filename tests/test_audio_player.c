#include "audio_player.h"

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

static void build_player_sseq(uint8_t *data, size_t size)
{
    assert(size >= 0x50u);
    memset(data, 0, size);
    memcpy(data, "SSEQ", 4u);
    put32(data + 8u, 0x50u);
    put16(data + 0x0Cu, 0x10u);
    put16(data + 0x0Eu, 1u);
    memcpy(data + 0x10u, "DATA", 4u);
    put32(data + 0x14u, 0x40u);
    put32(data + 0x18u, 0x1Cu);

    data[0x1Cu] = 0xFEu;
    put16(data + 0x1Du, 0x0003u);
    data[0x1Fu] = 0x93u;
    data[0x20u] = 1u;
    data[0x21u] = 0x30u;
    data[0x22u] = 0u;
    data[0x23u] = 0u;

    data[0x24u] = 0x81u;
    data[0x25u] = 5u;
    data[0x26u] = 0xC0u;
    data[0x27u] = 16u;
    data[0x28u] = 60u;
    data[0x29u] = 90u;
    data[0x2Au] = 2u;
    data[0x2Bu] = 62u;
    data[0x2Cu] = 80u;
    data[0x2Du] = 2u;
    data[0x2Eu] = 0xFFu;

    data[0x30u] = 0xC1u;
    data[0x31u] = 80u;
    data[0x32u] = 0xD5u;
    data[0x33u] = 64u;
    data[0x34u] = 65u;
    data[0x35u] = 100u;
    data[0x36u] = 1u;
    data[0x37u] = 0xFFu;
}

static void test_independent_tracks_and_timing(void)
{
    uint8_t data[0x50];
    PlatSseq sequence;
    PlatSseqPlayer player;
    PlatSseqNoteEvent event;
    PlatSseqPlayerStats stats;
    int saw_track0 = 0;
    int saw_track1 = 0;

    build_player_sseq(data, sizeof(data));
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sseq_player_start(&player, &sequence, 60u) == 0);

    while (plat_sseq_player_pop_note(&player, &event)) {
        if (event.track_no == 0u) {
            saw_track0 = 1;
            assert(event.note == 60u && event.duration == 2u);
            assert(event.program == 5u && event.pan == 16u);
            assert(event.volume == 127u && event.expression == 127u);
        } else if (event.track_no == 1u) {
            saw_track1 = 1;
            assert(event.note == 65u && event.duration == 1u);
            assert(event.volume == 80u && event.expression == 64u);
            assert(event.program == 0u && event.pan == 64u);
        }
    }
    assert(saw_track0 && saw_track1);

    plat_sseq_player_advance_frames(&player, 1u);
    assert(!plat_sseq_player_pop_note(&player, &event));
    plat_sseq_player_advance_frames(&player, 1u);
    assert(plat_sseq_player_pop_note(&player, &event));
    assert(event.track_no == 0u && event.note == 62u && event.duration == 2u);
    plat_sseq_player_get_stats(&player, &stats);
    assert(stats.current_tick >= 2u && stats.queued_events == 3u);
    assert(stats.dropped_events == 0u);
}

static void test_stop_and_invalid_rate(void)
{
    uint8_t data[0x50];
    PlatSseq sequence;
    PlatSseqPlayer player;

    build_player_sseq(data, sizeof(data));
    assert(plat_sseq_open(&sequence, (PlatAudioBlob){data, sizeof(data)}) == 0);
    assert(plat_sseq_player_start(&player, &sequence, 60u) == 0);
    assert(plat_sseq_player_is_playing(&player));
    plat_sseq_player_stop(&player);
    assert(!plat_sseq_player_is_playing(&player));
    assert(!plat_sseq_player_pop_note(&player, &(PlatSseqNoteEvent){0}));
    assert(plat_sseq_player_start(&player, &sequence, 0u) != 0);
}

int main(void)
{
    test_independent_tracks_and_timing();
    test_stop_and_invalid_rate();
    puts("native SSEQ track player tests: PASS");
    return 0;
}
