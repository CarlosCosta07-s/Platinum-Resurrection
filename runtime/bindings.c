#include "bindings.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UNKNOWN_KEY ((int)SDL_SCANCODE_UNKNOWN)
#define NO_BUTTON (-1)

static const char *const ACTION_NAMES[PLAT_BINDING_ACTION_COUNT] = {
    "Confirm (A)", "Back / Run (B)", "Select", "Start",
    "Move Right", "Move Left", "Move Up", "Move Down",
    "R", "L", "X", "Y"
};

static const int DEFAULT_KEYS[PLAT_BINDING_ACTION_COUNT][2] = {
    {SDL_SCANCODE_X, UNKNOWN_KEY},
    {SDL_SCANCODE_Z, UNKNOWN_KEY},
    {SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RSHIFT},
    {SDL_SCANCODE_RETURN, UNKNOWN_KEY},
    {SDL_SCANCODE_RIGHT, UNKNOWN_KEY},
    {SDL_SCANCODE_LEFT, UNKNOWN_KEY},
    {SDL_SCANCODE_UP, UNKNOWN_KEY},
    {SDL_SCANCODE_DOWN, UNKNOWN_KEY},
    {SDL_SCANCODE_W, UNKNOWN_KEY},
    {SDL_SCANCODE_Q, UNKNOWN_KEY},
    {SDL_SCANCODE_S, UNKNOWN_KEY},
    {SDL_SCANCODE_A, UNKNOWN_KEY}
};

static const int DEFAULT_BUTTONS[PLAT_BINDING_ACTION_COUNT] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
    SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y
};

static int keys[PLAT_BINDING_ACTION_COUNT][2];
static int buttons[PLAT_BINDING_ACTION_COUNT];
static char config_path[1024];
static int ready;

static void defaults(void)
{
    memcpy(keys, DEFAULT_KEYS, sizeof keys);
    memcpy(buttons, DEFAULT_BUTTONS, sizeof buttons);
    ready = 1;
}

static void ensure_ready(void)
{
    if (!ready) defaults();
}

const char *plat_bindings_action_name(unsigned action)
{
    return action < PLAT_BINDING_ACTION_COUNT ? ACTION_NAMES[action] : "";
}

static int reserved_key(int code)
{
    switch (code) {
    case SDL_SCANCODE_ESCAPE:
    case SDL_SCANCODE_TAB:
    case SDL_SCANCODE_C:
    case SDL_SCANCODE_F1:
    case SDL_SCANCODE_F7:
    case SDL_SCANCODE_F8:
    case SDL_SCANCODE_F9:
    case SDL_SCANCODE_F10:
    case SDL_SCANCODE_F11:
        return 1;
    default:
        return 0;
    }
}

static int valid_key(int code)
{
    return code > SDL_SCANCODE_UNKNOWN && code < SDL_NUM_SCANCODES &&
           !reserved_key(code);
}

static int valid_button(int code)
{
    switch (code) {
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_X:
    case SDL_CONTROLLER_BUTTON_Y:
    case SDL_CONTROLLER_BUTTON_BACK:
    case SDL_CONTROLLER_BUTTON_START:
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return 1;
    default:
        return 0;
    }
}

static int valid_key_map(const int map[PLAT_BINDING_ACTION_COUNT][2])
{
    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++) {
        if (!valid_key(map[i][0]) ||
            (map[i][1] != UNKNOWN_KEY && !valid_key(map[i][1])))
            return 0;
        for (unsigned j = i + 1; j < PLAT_BINDING_ACTION_COUNT; j++) {
            for (unsigned a = 0; a < 2; a++) {
                for (unsigned b = 0; b < 2; b++) {
                    if (map[i][a] != UNKNOWN_KEY && map[i][a] == map[j][b])
                        return 0;
                }
            }
        }
        if (map[i][1] != UNKNOWN_KEY && map[i][0] == map[i][1]) return 0;
    }
    return 1;
}

static int valid_button_map(const int map[PLAT_BINDING_ACTION_COUNT])
{
    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++) {
        if (!valid_button(map[i])) return 0;
        for (unsigned j = i + 1; j < PLAT_BINDING_ACTION_COUNT; j++)
            if (map[i] == map[j]) return 0;
    }
    return 1;
}

static void save(void)
{
    char temporary[1060];
    FILE *file;

    if (!config_path[0]) return;
    if (snprintf(temporary, sizeof temporary, "%s.tmp", config_path) >=
        (int)sizeof temporary) return;
    file = fopen(temporary, "w");
    if (!file) return;

    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++)
        fprintf(file, "keyboard_%u=%d,%d\n", i, keys[i][0], keys[i][1]);
    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++)
        fprintf(file, "gamepad_%u=%d\n", i, buttons[i]);

    {
        int okay = fflush(file) == 0;
        if (fclose(file) != 0) okay = 0;
        if (!okay) {
            remove(temporary);
            return;
        }
    }
#ifdef _WIN32
    /* rename() no Windows não substitui um destino existente. */
    remove(config_path);
#endif
    if (rename(temporary, config_path) != 0) remove(temporary);
}

void plat_bindings_load(const char *directory)
{
    char line[128];
    int loaded_keys[PLAT_BINDING_ACTION_COUNT][2];
    int loaded_buttons[PLAT_BINDING_ACTION_COUNT];
    FILE *file;

    defaults();
    config_path[0] = '\0';
    if (!directory || !directory[0]) return;

    if (snprintf(config_path, sizeof config_path, "%s%scontrols.cfg",
                 directory,
                 directory[strlen(directory) - 1] == '/' ||
                 directory[strlen(directory) - 1] == '\\' ? "" : "/") >=
        (int)sizeof config_path) {
        config_path[0] = '\0';
        return;
    }

    memcpy(loaded_keys, keys, sizeof loaded_keys);
    memcpy(loaded_buttons, buttons, sizeof loaded_buttons);
    file = fopen(config_path, "r");
    if (!file) return;

    while (fgets(line, sizeof line, file)) {
        char *equal;
        line[strcspn(line, "\\r\\n")] = '\\0';
        equal = strchr(line, '=');
        char *end;
        unsigned long index;
        long first, second;

        if (!equal) continue;
        *equal++ = '\0';
        index = strtoul(line + (strncmp(line, "keyboard_", 9) == 0 ? 9 :
                                strncmp(line, "gamepad_", 8) == 0 ? 8 : strlen(line)),
                        &end, 10);
        if (*end != '\0' || index >= PLAT_BINDING_ACTION_COUNT) continue;

        if (strncmp(line, "keyboard_", 9) == 0) {
            first = strtol(equal, &end, 10);
            if (end == equal || *end != ',') continue;
            second = strtol(end + 1, &end, 10);
            if (*end == '\n') end++;
            if (*end || first < 0 || first >= SDL_NUM_SCANCODES ||
                second < 0 || second >= SDL_NUM_SCANCODES) continue;
            loaded_keys[index][0] = (int)first;
            loaded_keys[index][1] = (int)second;
        } else if (strncmp(line, "gamepad_", 8) == 0) {
            first = strtol(equal, &end, 10);
            if (*end == '\n') end++;
            if (end == equal || *end || first < 0 || first > 255) continue;
            loaded_buttons[index] = (int)first;
        }
    }
    fclose(file);

    if (valid_key_map(loaded_keys)) memcpy(keys, loaded_keys, sizeof keys);
    if (valid_button_map(loaded_buttons)) memcpy(buttons, loaded_buttons, sizeof buttons);
}

int plat_bindings_keyboard(unsigned action, unsigned slot)
{
    ensure_ready();
    if (action >= PLAT_BINDING_ACTION_COUNT || slot > 1u) return UNKNOWN_KEY;
    return keys[action][slot];
}

int plat_bindings_gamepad(unsigned action)
{
    ensure_ready();
    return action < PLAT_BINDING_ACTION_COUNT ? buttons[action] : NO_BUTTON;
}

void plat_bindings_keyboard_label(unsigned action, char *out, size_t size)
{
    const char *first, *second;
    if (!out || size == 0) return;
    ensure_ready();
    if (action >= PLAT_BINDING_ACTION_COUNT) {
        snprintf(out, size, "Unbound");
        return;
    }
    first = SDL_GetScancodeName((SDL_Scancode)keys[action][0]);
    if (!first || !first[0]) first = "Unknown";
    if (keys[action][1] == UNKNOWN_KEY) {
        snprintf(out, size, "%s", first);
        return;
    }
    second = SDL_GetScancodeName((SDL_Scancode)keys[action][1]);
    if (!second || !second[0]) second = "Unknown";
    snprintf(out, size, "%s / %s", first, second);
}

void plat_bindings_gamepad_label(unsigned action, char *out, size_t size)
{
    static const char *const names[] = {
        "A", "B", "X", "Y", "Back", "Guide", "Start",
        "L3", "R3", "LB", "RB", "D-pad Up", "D-pad Down",
        "D-pad Left", "D-pad Right"
    };
    int button;
    if (!out || size == 0) return;
    ensure_ready();
    button = plat_bindings_gamepad(action);
    if (button < 0 || button >= (int)(sizeof names / sizeof names[0]))
        snprintf(out, size, "Unbound");
    else
        snprintf(out, size, "%s", names[button]);
}

int plat_bindings_set_keyboard(unsigned action, int scancode)
{
    int previous;

    ensure_ready();
    if (action >= PLAT_BINDING_ACTION_COUNT || !valid_key(scancode)) return 0;
    if (keys[action][0] == scancode) return 1;
    if (keys[action][1] == scancode) {
        keys[action][1] = UNKNOWN_KEY;
        keys[action][0] = scancode;
        save();
        return 1;
    }

    previous = keys[action][0];
    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++) {
        for (unsigned slot = 0; slot < 2; slot++) {
            if (i != action && keys[i][slot] == scancode) {
                keys[i][slot] = previous;
                i = PLAT_BINDING_ACTION_COUNT;
                break;
            }
        }
    }
    keys[action][0] = scancode;
    keys[action][1] = UNKNOWN_KEY;
    save();
    return 1;
}

int plat_bindings_set_gamepad(unsigned action, int button)
{
    int previous;

    ensure_ready();
    if (action >= PLAT_BINDING_ACTION_COUNT || !valid_button(button)) return 0;
    if (buttons[action] == button) return 1;
    previous = buttons[action];
    for (unsigned i = 0; i < PLAT_BINDING_ACTION_COUNT; i++) {
        if (i != action && buttons[i] == button) {
            buttons[i] = previous;
            break;
        }
    }
    buttons[action] = button;
    save();
    return 1;
}
