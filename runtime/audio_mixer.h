#ifndef PLAT_AUDIO_MIXER_H
#define PLAT_AUDIO_MIXER_H

#include "audio_data.h"

#define PLAT_AUDIO_VOICE_COUNT 16u

typedef enum {
    PLAT_AUDIO_ENV_OFF = 0,
    PLAT_AUDIO_ENV_ATTACK,
    PLAT_AUDIO_ENV_DECAY,
    PLAT_AUDIO_ENV_SUSTAIN,
    PLAT_AUDIO_ENV_RELEASE
} PlatAudioEnvelopeStage;

typedef struct {
    uint32_t gate_frames;       /* 0 keeps the voice gated until stop(). */
    uint32_t attack_frames;
    uint32_t decay_frames;
    uint32_t release_frames;
    int16_t pitch_semitones;    /* -48..+48 relative to the SWAV base note. */
    uint8_t volume;             /* 0..127 */
    uint8_t pan;                /* 0 = left, 64 = centre, 127 = right */
    uint8_t sustain;            /* 0..127 */
    uint8_t reserved;
} PlatAudioVoiceParams;

typedef struct {
    const int16_t *samples;     /* Borrowed; caller keeps it alive while active. */
    size_t sample_count;
    size_t loop_start;
    uint64_t phase_q32;
    uint64_t step_q32;
    uint32_t elapsed_frames;
    uint32_t gate_frames;
    uint32_t attack_frames;
    uint32_t decay_frames;
    uint32_t release_frames;
    int32_t envelope_q15;
    int32_t envelope_step_q15;
    int32_t release_step_q15;
    int32_t sustain_q15;
    int32_t volume_q15;
    int32_t left_gain_q15;
    int32_t right_gain_q15;
    uint8_t loop_enabled;
    uint8_t stage;
} PlatAudioVoice;

typedef struct {
    PlatAudioVoice voices[PLAT_AUDIO_VOICE_COUNT];
    uint32_t output_rate;
    uint8_t master_volume;
    uint64_t frames_mixed;
    uint64_t clipped_samples;
} PlatAudioMixer;

typedef struct {
    uint32_t active_voices;
    uint64_t frames_mixed;
    uint64_t clipped_samples;
} PlatAudioMixerStats;

int plat_audio_mixer_init(PlatAudioMixer *mixer, uint32_t output_rate);
void plat_audio_mixer_reset(PlatAudioMixer *mixer);
void plat_audio_mixer_set_master_volume(PlatAudioMixer *mixer, uint8_t volume);
int plat_audio_mixer_start_voice(PlatAudioMixer *mixer, unsigned voice_index,
                                 const int16_t *samples, size_t sample_count,
                                 size_t loop_start, int loop_enabled,
                                 uint16_t source_rate,
                                 const PlatAudioVoiceParams *params);
void plat_audio_mixer_stop_voice(PlatAudioMixer *mixer, unsigned voice_index);
void plat_audio_mixer_stop_all(PlatAudioMixer *mixer);
int plat_audio_mixer_voice_active(const PlatAudioMixer *mixer, unsigned voice_index);
void plat_audio_mixer_render(PlatAudioMixer *mixer, int16_t *stereo_out,
                             size_t frames);
void plat_audio_mixer_get_stats(const PlatAudioMixer *mixer,
                                PlatAudioMixerStats *stats);

#endif
