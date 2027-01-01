#ifndef PLAT_AUDIO_SSEQ_H
#define PLAT_AUDIO_SSEQ_H

#include "audio_data.h"

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t data_offset;
    size_t data_end;
    uint16_t tick_resolution;
} PlatSseq;

typedef enum {
    PLAT_SSEQ_EVENT_NOTE = 0,
    PLAT_SSEQ_EVENT_REST,
    PLAT_SSEQ_EVENT_PROGRAM,
    PLAT_SSEQ_EVENT_OPEN_TRACK,
    PLAT_SSEQ_EVENT_JUMP,
    PLAT_SSEQ_EVENT_CALL,
    PLAT_SSEQ_EVENT_ALLOC_TRACKS,
    PLAT_SSEQ_EVENT_LOOP_END,
    PLAT_SSEQ_EVENT_RETURN,
    PLAT_SSEQ_EVENT_END,
    PLAT_SSEQ_EVENT_PAN,
    PLAT_SSEQ_EVENT_VOLUME,
    PLAT_SSEQ_EVENT_EXPRESSION,
    PLAT_SSEQ_EVENT_TRANSPOSE,
    PLAT_SSEQ_EVENT_TEMPO,
    PLAT_SSEQ_EVENT_OTHER
} PlatSseqEventType;

typedef struct {
    size_t start;
    size_t end;
    PlatSseqEventType type;
    uint32_t duration;
    uint32_t target;
    uint16_t track_mask;
    uint8_t track_no;
    uint8_t note;
    uint8_t velocity;
    uint8_t argument;
    int value;
} PlatSseqEvent;

typedef struct {
    uint8_t track_no;
    uint32_t offset;
} PlatSseqTrackStart;

int plat_sseq_open(PlatSseq *sequence, PlatAudioBlob blob);
int plat_sseq_decode_event(const PlatSseq *sequence, size_t offset,
                           PlatSseqEvent *event);
int plat_sseq_track_starts(const PlatSseq *sequence,
                           PlatSseqTrackStart *tracks, size_t capacity,
                           uint16_t *allocated_mask);

#endif
