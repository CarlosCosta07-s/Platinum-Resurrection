#ifndef PLAT_AUDIO_PLAYER_H
#define PLAT_AUDIO_PLAYER_H

#include "audio_sseq.h"

#define PLAT_SSEQ_TRACK_COUNT 16u
#define PLAT_SSEQ_EVENT_QUEUE_CAPACITY 128u
#define PLAT_SSEQ_CALL_DEPTH 8u

typedef struct {
    uint32_t tick;
    uint32_t duration;
    uint8_t track_no;
    uint8_t note;
    uint8_t velocity;
    uint8_t program;
    uint8_t volume;
    uint8_t expression;
    uint8_t pan;
} PlatSseqNoteEvent;

typedef struct {
    uint8_t active;
    uint8_t track_no;
    uint8_t program;
    uint8_t volume;
    uint8_t expression;
    uint8_t pan;
    int8_t transpose;
    uint8_t call_depth;
    uint32_t pc;
    uint32_t wait_ticks;
    uint32_t call_stack[PLAT_SSEQ_CALL_DEPTH];
} PlatSseqTrackState;

typedef struct {
    uint32_t current_tick;
    uint32_t tempo_bpm;
    uint32_t completed_tracks;
    uint32_t command_budget_exhaustions;
    uint64_t queued_events;
    uint64_t dropped_events;
    uint32_t active_tracks;
} PlatSseqPlayerStats;

typedef struct {
    const PlatSseq *sequence; /* Borrowed; the sequence and its bytes must outlive playback. */
    PlatSseqTrackState tracks[PLAT_SSEQ_TRACK_COUNT];
    PlatSseqNoteEvent event_queue[PLAT_SSEQ_EVENT_QUEUE_CAPACITY];
    uint64_t tick_accumulator_q32;
    uint64_t tick_step_q32;
    uint64_t queued_events;
    uint64_t dropped_events;
    uint32_t current_tick;
    uint32_t tempo_bpm;
    uint32_t completed_tracks;
    uint32_t command_budget_exhaustions;
    uint16_t frame_rate;
    uint16_t allocated_mask;
    uint16_t queue_head;
    uint16_t queue_tail;
    uint16_t queue_count;
    uint8_t playing;
} PlatSseqPlayer;

int plat_sseq_player_start(PlatSseqPlayer *player, const PlatSseq *sequence,
                           uint16_t frame_rate);
void plat_sseq_player_stop(PlatSseqPlayer *player);
void plat_sseq_player_advance_frames(PlatSseqPlayer *player, uint32_t frames);
int plat_sseq_player_pop_note(PlatSseqPlayer *player, PlatSseqNoteEvent *out);
int plat_sseq_player_is_playing(const PlatSseqPlayer *player);
void plat_sseq_player_get_stats(const PlatSseqPlayer *player,
                                PlatSseqPlayerStats *stats);

#endif
