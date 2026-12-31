/*
 * Profiling de desempenho pertencente ao Platinum Resurrection.
 *
 * Os pontos de medição do motor GX são apenas ganchos: relógio, agregação,
 * ativação e relatório são implementados pelo runtime do port.
 * Desativado por padrão; PLAT_PROFILE=1 ativa a coleta.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "prof.h"

int eidos_prof_on;

static const char *const phase_names[EIDOS_PROF_COUNT] = {
    "step", "g3d", "2d", "sub2d", "present", "audio", "wait",
    "geom", "raster", "snapshot", "texdecode", "gldraw", "glupload",
    "render", "boot3d", "glread", "unpremultiply", "ui", "game"
};

static unsigned g_every = 120u;
static unsigned g_window_frames;
static unsigned long long g_frequency;
static unsigned long long g_last_frame_tick;
static unsigned long long g_window_elapsed;
static unsigned long long g_frame_ticks[EIDOS_PROF_COUNT];
static unsigned long long g_window_total[EIDOS_PROF_COUNT];
static unsigned long long g_window_max[EIDOS_PROF_COUNT];

void eidos_prof_enable(unsigned every)
{
    memset(g_frame_ticks, 0, sizeof g_frame_ticks);
    memset(g_window_total, 0, sizeof g_window_total);
    memset(g_window_max, 0, sizeof g_window_max);

    g_every = every ? every : 120u;
    g_window_frames = 0;
    g_last_frame_tick = 0;
    g_window_elapsed = 0;
    g_frequency = SDL_GetPerformanceFrequency();
    eidos_prof_on = g_frequency != 0;

    if (!eidos_prof_on) {
        fprintf(stderr, "PLAT_PROFILE: relógio de alta resolução indisponível\n");
    }
}

unsigned long long eidos_prof_begin(void)
{
    return eidos_prof_on ? SDL_GetPerformanceCounter() : 0;
}

void eidos_prof_end(int phase, unsigned long long t0)
{
    unsigned long long now;

    if (!eidos_prof_on || t0 == 0 ||
        phase < 0 || phase >= EIDOS_PROF_COUNT) {
        return;
    }

    now = SDL_GetPerformanceCounter();
    if (now >= t0) {
        g_frame_ticks[phase] += now - t0;
    }
}

void eidos_prof_frame(unsigned long long frame_no)
{
    unsigned long long now;
    unsigned phase;

    if (!eidos_prof_on) return;

    now = SDL_GetPerformanceCounter();
    if (g_last_frame_tick != 0 && now >= g_last_frame_tick) {
        g_window_elapsed += now - g_last_frame_tick;
    }
    g_last_frame_tick = now;

    for (phase = 0; phase < EIDOS_PROF_COUNT; phase++) {
        g_window_total[phase] += g_frame_ticks[phase];
        if (g_frame_ticks[phase] > g_window_max[phase]) {
            g_window_max[phase] = g_frame_ticks[phase];
        }
        g_frame_ticks[phase] = 0;
    }

    g_window_frames++;
    if (g_window_frames < g_every) return;

    {
        double fps = 0.0;

        if (g_window_frames > 1u && g_window_elapsed != 0) {
            fps = (double)(g_window_frames - 1u) *
                  (double)g_frequency / (double)g_window_elapsed;
        }

        fprintf(stderr,
                "[PLAT_PROFILE] quadro %llu | %u amostras | %.1f FPS | média/pico por quadro (ms):",
                frame_no, g_window_frames, fps);

        for (phase = 0; phase < EIDOS_PROF_COUNT; phase++) {
            if (g_window_total[phase] == 0 && g_window_max[phase] == 0) {
                continue;
            }

            fprintf(stderr, " %s %.3f/%.3f",
                    phase_names[phase],
                    (double)g_window_total[phase] * 1000.0 /
                        ((double)g_frequency * (double)g_window_frames),
                    (double)g_window_max[phase] * 1000.0 /
                        (double)g_frequency);
        }
        fputc('\n', stderr);
    }

    g_window_frames = 0;
    g_window_elapsed = 0;
    memset(g_window_total, 0, sizeof g_window_total);
    memset(g_window_max, 0, sizeof g_window_max);
}
