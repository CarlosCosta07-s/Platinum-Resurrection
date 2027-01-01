#include "audio_player.h"

#include <string.h>

#define Q32_ONE UINT64_C(4294967296)
#define TRACK_COMMAND_BUDGET 1024u
#define MAX_TEMPO_BPM 1000u

static uint32_t clamp_u7(int value)
{
    if (value < 0) return 0u;
    if (value > 127) return 127u;
    return (uint32_t)value;
}

static int8_t clamp_s8(int value)
{
    if (value < -128) return -128;
    if (value > 127) return 127;
    return (int8_t)value;
}

static void update_tick_step(PlatSseqPlayer *player)
{
    uint64_t numerator;

    if (player->sequence == NULL || player->frame_rate == 0u) {
        player->tick_step_q32 = 0u;
        return;
    }
    numerator = (uint64_t)player->tempo_bpm *
                player->sequence->tick_resolution;
    player->tick_step_q32 =
        (numerator << 32) / ((uint64_t)60u * player->frame_rate);
}

static unsigned active_track_count(const PlatSseqPlayer *player)
{
    unsigned count = 0u;
    unsigned i;

    for (i = 0u; i < PLAT_SSEQ_TRACK_COUNT; i++)
        if (player->tracks[i].active) count++;
    return count;
}

static void queue_note(PlatSseqPlayer *player,
                       const PlatSseqTrackState *track,
                       const PlatSseqEvent *event)
{
    PlatSseqNoteEvent note;
    int note_number;

    if (player->queue_count >= PLAT_SSEQ_EVENT_QUEUE_CAPACITY) {
        player->dropped_events++;
        return;
    }

    note_number = (int)event->note + (int)track->transpose;
    note.tick = player->current_tick;
    note.duration = event->duration;
    note.track_no = track->track_no;
    note.note = (uint8_t)(note_number < 0 ? 0 :
                          note_number > 127 ? 127 : note_number);
    note.velocity = (uint8_t)clamp_u7(event->velocity);
    note.program = track->program;
    note.volume = track->volume;
    note.expression = track->expression;
    note.pan = track->pan;

    player->event_queue[player->queue_tail] = note;
    player->queue_tail = (uint16_t)((player->queue_tail + 1u) %
                                    PLAT_SSEQ_EVENT_QUEUE_CAPACITY);
    player->queue_count++;
    player->queued_events++;
}

static PlatSseqTrackState *find_track(PlatSseqPlayer *player, uint8_t track_no)
{
    unsigned i;

    for (i = 0u; i < PLAT_SSEQ_TRACK_COUNT; i++) {
        if (player->tracks[i].active &&
            player->tracks[i].track_no == track_no) return &player->tracks[i];
    }
    return NULL;
}

static int start_track(PlatSseqPlayer *player, uint8_t track_no, uint32_t offset)
{
    PlatSseqTrackState *track = find_track(player, track_no);
    unsigned i;

    if (track != NULL) {
        track->pc = offset;
        track->wait_ticks = 0u;
        track->call_depth = 0u;
        return 1;
    }

    for (i = 0u; i < PLAT_SSEQ_TRACK_COUNT; i++) {
        if (!player->tracks[i].active) {
            memset(&player->tracks[i], 0, sizeof(player->tracks[i]));
            player->tracks[i].active = 1u;
            player->tracks[i].track_no = track_no;
            player->tracks[i].program = 0u;
            player->tracks[i].volume = 127u;
            player->tracks[i].expression = 127u;
            player->tracks[i].pan = 64u;
            player->tracks[i].pc = offset;
            return 1;
        }
    }
    return 0;
}

static void finish_track(PlatSseqPlayer *player, PlatSseqTrackState *track)
{
    if (track->active) {
        track->active = 0u;
        track->wait_ticks = 0u;
        player->completed_tracks++;
    }
}

static void run_track(PlatSseqPlayer *player, PlatSseqTrackState *track)
{
    unsigned commands;

    for (commands = 0u; commands < TRACK_COMMAND_BUDGET; commands++) {
        PlatSseqEvent event;

        if (track->pc < player->sequence->data_offset ||
            track->pc >= player->sequence->data_end ||
            plat_sseq_decode_event(player->sequence, track->pc, &event) != 0) {
            finish_track(player, track);
            return;
        }

        switch (event.type) {
        case PLAT_SSEQ_EVENT_NOTE:
            queue_note(player, track, &event);
            track->pc = (uint32_t)event.end;
            track->wait_ticks = event.duration;
            if (track->wait_ticks != 0u) return;
            break;

        case PLAT_SSEQ_EVENT_REST:
            track->pc = (uint32_t)event.end;
            track->wait_ticks = event.duration;
            if (track->wait_ticks != 0u) return;
            break;

        case PLAT_SSEQ_EVENT_PROGRAM:
            track->program = (uint8_t)clamp_u7(event.value);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_PAN:
            track->pan = (uint8_t)clamp_u7(event.value);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_VOLUME:
            track->volume = (uint8_t)clamp_u7(event.value);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_EXPRESSION:
            track->expression = (uint8_t)clamp_u7(event.value);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_TRANSPOSE:
            track->transpose = clamp_s8(event.value);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_TEMPO:
            if (event.value > 0) {
                uint32_t tempo = (uint32_t)event.value;
                player->tempo_bpm = tempo > MAX_TEMPO_BPM
                    ? MAX_TEMPO_BPM : tempo;
                update_tick_step(player);
            }
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_ALLOC_TRACKS:
            player->allocated_mask = event.track_mask;
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_OPEN_TRACK:
            (void)start_track(player, event.track_no, event.target);
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_JUMP:
            track->pc = event.target;
            break;

        case PLAT_SSEQ_EVENT_CALL:
            if (track->call_depth >= PLAT_SSEQ_CALL_DEPTH) {
                finish_track(player, track);
                return;
            }
            track->call_stack[track->call_depth++] = (uint32_t)event.end;
            track->pc = event.target;
            break;

        case PLAT_SSEQ_EVENT_RETURN:
            if (track->call_depth == 0u) {
                finish_track(player, track);
                return;
            }
            track->pc = track->call_stack[--track->call_depth];
            break;

        case PLAT_SSEQ_EVENT_LOOP_END:
        case PLAT_SSEQ_EVENT_OTHER:
            track->pc = (uint32_t)event.end;
            break;

        case PLAT_SSEQ_EVENT_END:
        default:
            finish_track(player, track);
            return;
        }
    }

    /* A same-tick jump/call loop must not monopolise the game or audio pump. */
    player->command_budget_exhaustions++;
    finish_track(player, track);
}

static void advance_one_tick(PlatSseqPlayer *player)
{
    unsigned i;

    player->current_tick++;
    for (i = 0u; i < PLAT_SSEQ_TRACK_COUNT; i++) {
        PlatSseqTrackState *track = &player->tracks[i];
        if (!track->active || track->wait_ticks == 0u) continue;
        track->wait_ticks--;
        if (track->wait_ticks == 0u) run_track(player, track);
    }

    if (active_track_count(player) == 0u) player->playing = 0u;
}

int plat_sseq_player_start(PlatSseqPlayer *player, const PlatSseq *sequence,
                           uint16_t frame_rate)
{
    PlatSseqTrackStart starts[PLAT_SSEQ_TRACK_COUNT];
    uint16_t allocated_mask = 0u;
    int count;
    int i;

    if (player == NULL || sequence == NULL || sequence->data == NULL ||
        sequence->tick_resolution == 0u || frame_rate == 0u ||
        frame_rate > 1000u) return -1;

    memset(player, 0, sizeof(*player));
    player->sequence = sequence;
    player->frame_rate = frame_rate;
    player->tempo_bpm = 120u;
    count = plat_sseq_track_starts(sequence, starts,
                                   PLAT_SSEQ_TRACK_COUNT, &allocated_mask);
    if (count <= 0) {
        memset(player, 0, sizeof(*player));
        return -1;
    }

    player->allocated_mask = allocated_mask;
    for (i = 0; i < count; i++) {
        if (!start_track(player, starts[i].track_no, starts[i].offset)) {
            memset(player, 0, sizeof(*player));
            return -1;
        }
    }

    player->playing = 1u;
    update_tick_step(player);
    for (i = 0; i < (int)PLAT_SSEQ_TRACK_COUNT; i++) {
        if (player->tracks[i].active) run_track(player, &player->tracks[i]);
    }
    if (active_track_count(player) == 0u) player->playing = 0u;
    return 0;
}

void plat_sseq_player_stop(PlatSseqPlayer *player)
{
    unsigned i;

    if (player == NULL) return;
    player->playing = 0u;
    player->queue_count = 0u;
    player->queue_head = 0u;
    player->queue_tail = 0u;
    for (i = 0u; i < PLAT_SSEQ_TRACK_COUNT; i++)
        player->tracks[i].active = 0u;
}

void plat_sseq_player_advance_frames(PlatSseqPlayer *player, uint32_t frames)
{
    uint32_t frame;

    if (player == NULL || !player->playing || player->tick_step_q32 == 0u)
        return;

    for (frame = 0u; frame < frames && player->playing; frame++) {
        player->tick_accumulator_q32 += player->tick_step_q32;
        while (player->tick_accumulator_q32 >= Q32_ONE && player->playing) {
            player->tick_accumulator_q32 -= Q32_ONE;
            advance_one_tick(player);
        }
    }
}

int plat_sseq_player_pop_note(PlatSseqPlayer *player, PlatSseqNoteEvent *out)
{
    if (player == NULL || out == NULL || player->queue_count == 0u) return 0;
    *out = player->event_queue[player->queue_head];
    player->queue_head = (uint16_t)((player->queue_head + 1u) %
                                    PLAT_SSEQ_EVENT_QUEUE_CAPACITY);
    player->queue_count--;
    return 1;
}

int plat_sseq_player_is_playing(const PlatSseqPlayer *player)
{
    return player != NULL && player->playing != 0u;
}

void plat_sseq_player_get_stats(const PlatSseqPlayer *player,
                                PlatSseqPlayerStats *stats)
{
    if (player == NULL || stats == NULL) return;
    stats->current_tick = player->current_tick;
    stats->tempo_bpm = player->tempo_bpm;
    stats->completed_tracks = player->completed_tracks;
    stats->command_budget_exhaustions = player->command_budget_exhaustions;
    stats->queued_events = player->queued_events;
    stats->dropped_events = player->dropped_events;
    stats->active_tracks = active_track_count(player);
}
