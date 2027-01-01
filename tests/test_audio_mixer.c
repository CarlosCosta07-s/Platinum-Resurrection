#include "audio_mixer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static PlatAudioVoiceParams full_left_params(void)
{
    PlatAudioVoiceParams params;
    memset(&params, 0, sizeof(params));
    params.volume = 127u;
    params.pan = 0u;
    params.sustain = 127u;
    return params;
}

static void test_basic_voice(void)
{
    PlatAudioMixer mixer;
    PlatAudioVoiceParams params = full_left_params();
    const int16_t samples[] = {12000, 12000, 12000, 12000};
    int16_t output[8] = {0};

    assert(plat_audio_mixer_init(&mixer, 32768u) == 0);
    assert(plat_audio_mixer_start_voice(&mixer, 0u, samples, 4u, 0u, 0,
                                        32768u, &params) == 0);
    plat_audio_mixer_render(&mixer, output, 4u);
    assert(output[0] == 12000 && output[1] == 0);
    assert(output[2] == 12000 && output[3] == 0);
    assert(output[4] == 12000 && output[5] == 0);
    assert(output[6] == 12000 && output[7] == 0);
    assert(!plat_audio_mixer_voice_active(&mixer, 0u));
}

static void test_loop_and_pitch(void)
{
    PlatAudioMixer mixer;
    PlatAudioVoiceParams params = full_left_params();
    const int16_t samples[] = {1000, 2000, 3000, 4000};
    int16_t output[16] = {0};

    params.pitch_semitones = 12;
    assert(plat_audio_mixer_init(&mixer, 32768u) == 0);
    assert(plat_audio_mixer_start_voice(&mixer, 1u, samples, 4u, 1u, 1,
                                        32768u, &params) == 0);
    plat_audio_mixer_render(&mixer, output, 8u);
    assert(output[0] == 1000);
    assert(output[2] == 3000);
    assert(output[4] == 2000);
    assert(output[6] == 4000);
    assert(output[8] == 3000);
    assert(plat_audio_mixer_voice_active(&mixer, 1u));
}

static void test_release_and_mix(void)
{
    PlatAudioMixer mixer;
    PlatAudioVoiceParams params = full_left_params();
    const int16_t samples[] = {20000, 20000, 20000, 20000};
    int16_t output[8] = {0};
    PlatAudioMixerStats stats;

    assert(plat_audio_mixer_init(&mixer, 32768u) == 0);
    params.release_frames = 2u;
    assert(plat_audio_mixer_start_voice(&mixer, 0u, samples, 4u, 0u, 1,
                                        32768u, &params) == 0);
    assert(plat_audio_mixer_start_voice(&mixer, 1u, samples, 4u, 0u, 1,
                                        32768u, &params) == 0);
    plat_audio_mixer_render(&mixer, output, 2u);
    assert(output[0] == 32767);
    plat_audio_mixer_stop_voice(&mixer, 0u);
    plat_audio_mixer_stop_voice(&mixer, 1u);
    plat_audio_mixer_render(&mixer, output, 4u);
    assert(!plat_audio_mixer_voice_active(&mixer, 0u));
    assert(!plat_audio_mixer_voice_active(&mixer, 1u));
    plat_audio_mixer_get_stats(&mixer, &stats);
    assert(stats.active_voices == 0u);
    assert(stats.frames_mixed == 6u);
    assert(stats.clipped_samples > 0u);
}

static void test_validation(void)
{
    PlatAudioMixer mixer;
    PlatAudioVoiceParams params = full_left_params();
    const int16_t sample = 1;

    assert(plat_audio_mixer_init(&mixer, 32768u) == 0);
    assert(plat_audio_mixer_start_voice(&mixer, PLAT_AUDIO_VOICE_COUNT,
                                        &sample, 1u, 0u, 0, 32768u,
                                        &params) != 0);
    params.pitch_semitones = 49;
    assert(plat_audio_mixer_start_voice(&mixer, 0u, &sample, 1u, 0u, 0,
                                        32768u, &params) != 0);
}

int main(void)
{
    test_basic_voice();
    test_loop_and_pitch();
    test_release_and_mix();
    test_validation();
    puts("native fixed-point audio mixer tests: PASS");
    return 0;
}
