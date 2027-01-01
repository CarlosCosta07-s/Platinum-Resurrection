#include "audio_mixer.h"

#include <limits.h>
#include <string.h>

#define Q15_ONE 32767
#define Q16_ONE 65536u
#define Q32_ONE UINT64_C(4294967296)
#define MAX_SOURCE_SAMPLES (64u * 1024u * 1024u)
#define MAX_ENVELOPE_FRAMES INT32_MAX

static int16_t clamp_s16(int64_t value)
{
    if (value > INT16_MAX) return INT16_MAX;
    if (value < INT16_MIN) return INT16_MIN;
    return (int16_t)value;
}

static uint64_t pitch_step(uint32_t source_rate, uint32_t output_rate,
                           int semitones)
{
    /* Q16.16 ratios for one semitone and its reciprocal. */
    const uint32_t up = 69433u;
    const uint32_t down = 61858u;
    uint64_t step = ((uint64_t)source_rate << 32) / output_rate;
    unsigned i;

    if (semitones > 0) {
        for (i = 0u; i < (unsigned)semitones; i++)
            step = (step * up) >> 16;
    } else {
        for (i = 0u; i < (unsigned)(-semitones); i++)
            step = (step * down) >> 16;
    }
    return step == 0u ? 1u : step;
}

static void envelope_begin_release(PlatAudioVoice *voice)
{
    if (voice->stage == PLAT_AUDIO_ENV_OFF ||
        voice->stage == PLAT_AUDIO_ENV_RELEASE) return;
    if (voice->release_frames == 0u || voice->envelope_q15 <= 0) {
        voice->envelope_q15 = 0;
        voice->stage = PLAT_AUDIO_ENV_OFF;
        return;
    }
    voice->release_step_q15 =
        (voice->envelope_q15 + (int32_t)voice->release_frames - 1) /
        (int32_t)voice->release_frames;
    if (voice->release_step_q15 < 1) voice->release_step_q15 = 1;
    voice->stage = PLAT_AUDIO_ENV_RELEASE;
}

static void envelope_advance(PlatAudioVoice *voice)
{
    switch ((PlatAudioEnvelopeStage)voice->stage) {
    case PLAT_AUDIO_ENV_ATTACK:
        voice->envelope_q15 += voice->envelope_step_q15;
        if (voice->envelope_q15 >= Q15_ONE) {
            voice->envelope_q15 = Q15_ONE;
            if (voice->decay_frames == 0u) {
                voice->envelope_q15 = voice->sustain_q15;
                voice->stage = PLAT_AUDIO_ENV_SUSTAIN;
            } else {
                voice->envelope_step_q15 =
                    (Q15_ONE - voice->sustain_q15 +
                     (int32_t)voice->decay_frames - 1) /
                    (int32_t)voice->decay_frames;
                if (voice->envelope_step_q15 < 1) voice->envelope_step_q15 = 1;
                voice->stage = PLAT_AUDIO_ENV_DECAY;
            }
        }
        break;
    case PLAT_AUDIO_ENV_DECAY:
        voice->envelope_q15 -= voice->envelope_step_q15;
        if (voice->envelope_q15 <= voice->sustain_q15) {
            voice->envelope_q15 = voice->sustain_q15;
            voice->stage = PLAT_AUDIO_ENV_SUSTAIN;
        }
        break;
    case PLAT_AUDIO_ENV_RELEASE:
        voice->envelope_q15 -= voice->release_step_q15;
        if (voice->envelope_q15 <= 0) {
            voice->envelope_q15 = 0;
            voice->stage = PLAT_AUDIO_ENV_OFF;
        }
        break;
    case PLAT_AUDIO_ENV_SUSTAIN:
    case PLAT_AUDIO_ENV_OFF:
    default:
        break;
    }
}

static int16_t interpolate_sample(const PlatAudioVoice *voice)
{
    size_t index = (size_t)(voice->phase_q32 >> 32);
    size_t next;
    uint32_t fraction;
    int32_t first;
    int32_t second;
    int64_t delta;

    if (index >= voice->sample_count) index = voice->sample_count - 1u;
    next = index + 1u;
    if (next >= voice->sample_count)
        next = voice->loop_enabled ? voice->loop_start : index;
    fraction = (uint32_t)((voice->phase_q32 >> 16) & 0xFFFFu);
    first = voice->samples[index];
    second = voice->samples[next];
    delta = (int64_t)(second - first) * fraction;
    return (int16_t)(first + (int32_t)(delta / (int64_t)Q16_ONE));
}

static void advance_phase(PlatAudioVoice *voice)
{
    uint64_t end_phase = (uint64_t)voice->sample_count << 32;

    voice->phase_q32 += voice->step_q32;
    if (voice->phase_q32 < end_phase) return;
    if (!voice->loop_enabled || voice->loop_start >= voice->sample_count) {
        voice->stage = PLAT_AUDIO_ENV_OFF;
        return;
    }

    {
        uint64_t loop_phase = (uint64_t)voice->loop_start << 32;
        uint64_t loop_length = end_phase - loop_phase;
        uint64_t overrun = voice->phase_q32 - end_phase;
        voice->phase_q32 = loop_phase + (overrun % loop_length);
    }
}

int plat_audio_mixer_init(PlatAudioMixer *mixer, uint32_t output_rate)
{
    if (mixer == NULL || output_rate < 8000u || output_rate > 192000u)
        return -1;
    memset(mixer, 0, sizeof(*mixer));
    mixer->output_rate = output_rate;
    mixer->master_volume = 127u;
    return 0;
}

void plat_audio_mixer_reset(PlatAudioMixer *mixer)
{
    uint32_t rate;
    uint8_t master;

    if (mixer == NULL) return;
    rate = mixer->output_rate;
    master = mixer->master_volume;
    memset(mixer, 0, sizeof(*mixer));
    mixer->output_rate = rate;
    mixer->master_volume = master;
}

void plat_audio_mixer_set_master_volume(PlatAudioMixer *mixer, uint8_t volume)
{
    if (mixer == NULL) return;
    mixer->master_volume = volume > 127u ? 127u : volume;
}

int plat_audio_mixer_start_voice(PlatAudioMixer *mixer, unsigned voice_index,
                                 const int16_t *samples, size_t sample_count,
                                 size_t loop_start, int loop_enabled,
                                 uint16_t source_rate,
                                 const PlatAudioVoiceParams *params)
{
    PlatAudioVoice voice;

    if (mixer == NULL || params == NULL ||
        voice_index >= PLAT_AUDIO_VOICE_COUNT || samples == NULL ||
        sample_count == 0u || sample_count > MAX_SOURCE_SAMPLES ||
        source_rate == 0u || source_rate > 192000u || mixer->output_rate == 0u ||
        (loop_enabled && loop_start >= sample_count) ||
        params->volume > 127u || params->pan > 127u ||
        params->sustain > 127u || params->pitch_semitones < -48 ||
        params->pitch_semitones > 48 ||
        params->gate_frames > MAX_ENVELOPE_FRAMES ||
        params->attack_frames > MAX_ENVELOPE_FRAMES ||
        params->decay_frames > MAX_ENVELOPE_FRAMES ||
        params->release_frames > MAX_ENVELOPE_FRAMES) return -1;

    memset(&voice, 0, sizeof(voice));
    voice.samples = samples;
    voice.sample_count = sample_count;
    voice.loop_start = loop_start;
    voice.loop_enabled = loop_enabled != 0;
    voice.step_q32 = pitch_step(source_rate, mixer->output_rate,
                                params->pitch_semitones);
    voice.gate_frames = params->gate_frames;
    voice.attack_frames = params->attack_frames;
    voice.decay_frames = params->decay_frames;
    voice.release_frames = params->release_frames;
    voice.volume_q15 = ((int32_t)params->volume * Q15_ONE) / 127;
    voice.left_gain_q15 = ((int32_t)(127u - params->pan) * Q15_ONE) / 127;
    voice.right_gain_q15 = ((int32_t)params->pan * Q15_ONE) / 127;
    voice.sustain_q15 = ((int32_t)params->sustain * Q15_ONE) / 127;

    if (voice.attack_frames == 0u) {
        voice.envelope_q15 = Q15_ONE;
        if (voice.decay_frames == 0u) {
            voice.envelope_q15 = voice.sustain_q15;
            voice.stage = PLAT_AUDIO_ENV_SUSTAIN;
        } else {
            voice.envelope_step_q15 =
                (Q15_ONE - voice.sustain_q15 +
                 (int32_t)voice.decay_frames - 1) /
                (int32_t)voice.decay_frames;
            if (voice.envelope_step_q15 < 1) voice.envelope_step_q15 = 1;
            voice.stage = PLAT_AUDIO_ENV_DECAY;
        }
    } else {
        voice.envelope_step_q15 =
            (Q15_ONE + (int32_t)voice.attack_frames - 1) /
            (int32_t)voice.attack_frames;
        if (voice.envelope_step_q15 < 1) voice.envelope_step_q15 = 1;
        voice.stage = PLAT_AUDIO_ENV_ATTACK;
    }

    mixer->voices[voice_index] = voice;
    return 0;
}

void plat_audio_mixer_stop_voice(PlatAudioMixer *mixer, unsigned voice_index)
{
    if (mixer == NULL || voice_index >= PLAT_AUDIO_VOICE_COUNT) return;
    envelope_begin_release(&mixer->voices[voice_index]);
}

void plat_audio_mixer_stop_all(PlatAudioMixer *mixer)
{
    unsigned i;
    if (mixer == NULL) return;
    for (i = 0u; i < PLAT_AUDIO_VOICE_COUNT; i++)
        envelope_begin_release(&mixer->voices[i]);
}

int plat_audio_mixer_voice_active(const PlatAudioMixer *mixer, unsigned voice_index)
{
    if (mixer == NULL || voice_index >= PLAT_AUDIO_VOICE_COUNT) return 0;
    return mixer->voices[voice_index].stage != PLAT_AUDIO_ENV_OFF;
}

void plat_audio_mixer_render(PlatAudioMixer *mixer, int16_t *stereo_out,
                             size_t frames)
{
    size_t frame;
    unsigned i;
    int32_t master_q15;

    if (stereo_out == NULL || mixer == NULL || mixer->output_rate == 0u)
        return;
    master_q15 = ((int32_t)mixer->master_volume * Q15_ONE) / 127;

    for (frame = 0u; frame < frames; frame++) {
        int64_t left = 0;
        int64_t right = 0;

        for (i = 0u; i < PLAT_AUDIO_VOICE_COUNT; i++) {
            PlatAudioVoice *voice = &mixer->voices[i];
            int32_t sample;
            int64_t scaled;

            if (voice->stage == PLAT_AUDIO_ENV_OFF) continue;
            if (voice->gate_frames != 0u &&
                voice->elapsed_frames >= voice->gate_frames)
                envelope_begin_release(voice);
            if (voice->stage == PLAT_AUDIO_ENV_OFF) continue;

            sample = interpolate_sample(voice);
            scaled = (int64_t)sample * voice->envelope_q15;
            scaled = (scaled * voice->volume_q15) >> 30;
            scaled = (scaled * master_q15) >> 15;
            left += (scaled * voice->left_gain_q15) >> 15;
            right += (scaled * voice->right_gain_q15) >> 15;

            advance_phase(voice);
            envelope_advance(voice);
            voice->elapsed_frames++;
        }

        {
            int64_t unclamped_left = left;
            int64_t unclamped_right = right;
            int16_t out_left = clamp_s16(left);
            int16_t out_right = clamp_s16(right);
            stereo_out[frame * 2u] = out_left;
            stereo_out[frame * 2u + 1u] = out_right;
            if (unclamped_left != out_left) mixer->clipped_samples++;
            if (unclamped_right != out_right) mixer->clipped_samples++;
        }
    }
    mixer->frames_mixed += frames;
}

void plat_audio_mixer_get_stats(const PlatAudioMixer *mixer,
                                PlatAudioMixerStats *stats)
{
    unsigned i;

    if (mixer == NULL || stats == NULL) return;
    memset(stats, 0, sizeof(*stats));
    for (i = 0u; i < PLAT_AUDIO_VOICE_COUNT; i++) {
        if (mixer->voices[i].stage != PLAT_AUDIO_ENV_OFF)
            stats->active_voices++;
    }
    stats->frames_mixed = mixer->frames_mixed;
    stats->clipped_samples = mixer->clipped_samples;
}
