#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *key; int choices, initial; } TABLE[PLAT_SET_COUNT] = {
    {"fullscreen", 2, 0}, {"screen_layout", 2, 0}, {"scale_3d", 2, 0}, {"smooth_filter", 2, 0},
    {"camera", 3, 0}, {"show_fps", 2, 0}, {"turbo_speed", 4, 1},
    {"turbo_mode", 2, 0}, {"pause_unfocused", 2, 0},
    {"auto_run", 2, 0}, {"stick_deadzone", 4, 2},
    {"cursor_deadzone", 4, 1}, {"cursor_speed", 4, 1},
    {"volume", 11, 10}
};

static int values[PLAT_SET_COUNT];
static int ready;
static char path[1024];

static void defaults(void)
{
    for (int i = 0; i < PLAT_SET_COUNT; i++) values[i] = TABLE[i].initial;
    ready = 1;
}

void plat_settings_load(const char *directory)
{
    char line[96];
    FILE *f;

    defaults();
    path[0] = '\0';
    if (!directory || !directory[0]) return;
    snprintf(path, sizeof path, "%s/settings.cfg", directory);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        for (int i = 0; i < PLAT_SET_COUNT; i++) {
            long v = strtol(eq + 1, NULL, 10);
            if (!strcmp(line, TABLE[i].key) && v >= 0 && v < TABLE[i].choices)
                values[i] = (int)v;
        }
    }
    fclose(f);
}

static void save(void)
{
    FILE *f;

    if (!path[0] || !(f = fopen(path, "w"))) return;
    for (int i = 0; i < PLAT_SET_COUNT; i++)
        fprintf(f, "%s=%d\n", TABLE[i].key, values[i]);
    fclose(f);
}

int plat_setting(PlatSetting s)
{
    if (!ready) defaults();
    return values[s];
}

int plat_setting_choices(PlatSetting s) { return TABLE[s].choices; }

void plat_setting_override(PlatSetting s, int value)
{
    if (!ready) defaults();
    if (value >= 0 && value < TABLE[s].choices) values[s] = value;
}

void plat_setting_step(PlatSetting s, int delta)
{
    int n = TABLE[s].choices;

    if (!ready) defaults();
    values[s] = ((values[s] + delta) % n + n) % n;
    save();
}
