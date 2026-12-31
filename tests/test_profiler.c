#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <SDL.h>
#include "prof.h"

static Uint64 fake_counter;
static Uint64 fake_frequency = 1000u;

Uint64 SDL_GetPerformanceCounter(void)
{
    return fake_counter;
}

Uint64 SDL_GetPerformanceFrequency(void)
{
    return fake_frequency;
}

int main(void)
{
    unsigned long long start;
    char report[1024];
    FILE *capture;
    int saved_stderr;

    /* Sem ativação explícita, os pontos de medição devem ser neutros. */
    assert(eidos_prof_on == 0);
    assert(eidos_prof_begin() == 0);
    eidos_prof_end(EIDOS_PROF_GEOM, 10u);

    fake_counter = 1000u;
    eidos_prof_enable(2u);
    assert(eidos_prof_on == 1);

    fake_counter = 1100u;
    start = eidos_prof_begin();
    fake_counter = 1125u;
    eidos_prof_end(EIDOS_PROF_GEOM, start);
    eidos_prof_end(-1, start);
    eidos_prof_end(EIDOS_PROF_COUNT, start);
    fake_counter = 1200u;
    eidos_prof_frame(1u);

    fake_counter = 1300u;
    start = eidos_prof_begin();
    fake_counter = 1330u;
    eidos_prof_end(EIDOS_PROF_RASTER, start);
    fake_counter = 1400u;

    capture = tmpfile();
    assert(capture != NULL);
    fflush(stderr);
    saved_stderr = dup(STDERR_FILENO);
    assert(saved_stderr >= 0);
    assert(dup2(fileno(capture), STDERR_FILENO) >= 0);
    eidos_prof_frame(2u);
    fflush(stderr);
    assert(dup2(saved_stderr, STDERR_FILENO) >= 0);
    close(saved_stderr);

    rewind(capture);
    {
        size_t count = fread(report, 1, sizeof report - 1u, capture);
        report[count] = '\0';
    }
    fclose(capture);

    assert(strstr(report, "[PLAT_PROFILE] quadro 2") != NULL);
    assert(strstr(report, "2 amostras") != NULL);
    assert(strstr(report, "5.0 FPS") != NULL);
    assert(strstr(report, "geom 12.500/25.000") != NULL);
    assert(strstr(report, "raster 15.000/30.000") != NULL);

    /* Frequência inválida desativa a coleta de forma segura. */
    fake_frequency = 0;
    eidos_prof_enable(1u);
    assert(eidos_prof_on == 0);
    assert(eidos_prof_begin() == 0);

    puts("project-owned profiler tests: PASS");
    return 0;
}
