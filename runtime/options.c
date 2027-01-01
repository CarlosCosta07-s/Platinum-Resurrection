#include "options.h"

#include <stdio.h>
#include <string.h>

#include "rt.h"
#include "settings.h"
#include "bindings.h"

#define KEY_A 0x001u
#define KEY_B 0x002u
#define KEY_RIGHT 0x010u
#define KEY_LEFT 0x020u
#define KEY_UP 0x040u
#define KEY_DOWN 0x080u
#define KEY_R 0x100u
#define KEY_L 0x200u

/* OptionsMenuData (pret): state@4, saveSelections/cursor@16, entries@92,
 * cada entrada {u16 numChoices, u16 selected, String *choices[20]}. */
#define APP_DATA 28u
#define OM_STATE 4u
#define OM_FLAGS 16u
#define OM_ENTRIES 92u
#define OM_ENTRY_SIZE 84u
#define OM_FRAME_ENTRY 5u
#define OM_STATE_INPUT 2u
#define OM_STATE_TEARDOWN 6u
#define GAME_ROWS 6u

static const char *const GAME_LABELS[GAME_ROWS] = {
    "Text Speed", "Sound", "Battle Scene", "Battle Style", "Button Mode", "Text Box Frame"
};
static const char *const GAME_HELP[GAME_ROWS] = {
    "How fast dialogue appears.", "Stereo or mono output.",
    "Show attack animations in battle.",
    "Shift lets you switch when the foe sends a new Pok\xe9mon.",
    "What the L button and START do in the game.",
    "Frame style of the original dialogue windows."
};
static const char *const GAME_VALUES[5][3] = {
    {"Slow", "Normal", "Fast"}, {"Stereo", "Mono"}, {"On", "Off"},
    {"Shift", "Set"}, {"Normal", "Start = X", "L = A"}
};

static const struct { PlatSetting setting; const char *label, *help, *values[4]; }
VIDEO_ROWS[] = {
    {PLAT_SET_LAYOUT, "Screen Layout",
     "Use the modern single-screen widescreen view or the classic Nintendo DS dual-screen layout. Shortcut: F10.",
     {"Single screen", "Dual screen"}},
    {PLAT_SET_FULLSCREEN, "Display", "Play in a window or fill the screen. Shortcut: F11.",
     {"Window", "Fullscreen"}},
    {PLAT_SET_SCALE_3D, "3D Resolution", "2x renders four times more pixels. Shortcut: F7.",
     {"Native", "2x"}},
    {PLAT_SET_FILTER, "Image Filter", "Sharp pixels or a smoothed picture. Shortcut: F8.",
     {"Sharp", "Smooth"}},
    {PLAT_SET_CAMERA, "Field Camera", "How much of the world the widescreen view shows. Shortcut: F9.",
     {"Wide", "Wider", "Closer"}},
    {PLAT_SET_SHOW_FPS, "Show FPS", "Frames per second in the window title.",
     {"Off", "On"}},
}, COMFORT_ROWS[] = {
    {PLAT_SET_TURBO_SPEED, "Turbo Speed", "Game speed while turbo is on.",
     {"2x", "3x", "4x", "Unlimited"}},
    {PLAT_SET_TURBO_MODE, "Turbo Button", "Tab or right stick click: hold it, or press once to switch.",
     {"Hold", "Toggle"}},
    {PLAT_SET_BACKGROUND, "Window Unfocused", "Pause the game when you switch to another window.",
     {"Keep playing", "Pause"}},
    {PLAT_SET_AUTO_RUN, "Auto Run", "Hold the run button automatically while moving freely in the field.",
     {"Off", "On"}},
    {PLAT_SET_STICK_DEADZONE, "Move Stick Deadzone", "Higher values ignore more accidental movement near the stick center.",
     {"Very low", "Low", "Original", "High"}},
    {PLAT_SET_CURSOR_DEADZONE, "Touch Stick Deadzone", "Adjust how far the right stick must move before the touch cursor responds.",
     {"Low", "Original", "High", "Very high"}},
    {PLAT_SET_CURSOR_SPEED, "Touch Cursor Speed", "Adjust how quickly the right stick moves the touch cursor.",
     {"Slow", "Normal", "Fast", "Very fast"}},
    {PLAT_SET_VOLUME, "Volume", "Overall loudness of the port.", {0}},
};

static uint32_t game_entry, game_data;
static uint64_t frame_number, game_seen;
static int manual_open, game_closing;
static unsigned tab, row, control_device;
static int control_capture;
static char control_status[72];
static uint16_t previous, swallow;

static void start_capture(unsigned device, unsigned selected_row)
{
    if (selected_row >= PLAT_OPT_CONTROL_ROWS) return;
    row = selected_row;
    control_device = device ? 1u : 0u;
    control_capture = 1;
    snprintf(control_status, sizeof control_status, "%s",
             control_device ? "Press a gamepad button..." : "Press a keyboard key...");
}

static int in_ram(uint32_t a, uint32_t size)
{
    return a >= 0x02000000u && a < 0x02400000u && size <= 0x02400000u - a;
}

void plat_options_init(uint32_t game_options_main)
{
    game_entry = game_options_main;
    game_data = 0;
    manual_open = 0;
    tab = row = 0;
    previous = swallow = 0;
    game_seen = 0;
    frame_number = 100;
    control_device = 0;
    control_capture = 0;
    snprintf(control_status, sizeof control_status, "Select a binding to change.");
}

static uint32_t entry_addr(unsigned i) { return game_data + OM_ENTRIES + i * OM_ENTRY_SIZE; }

static int game_active(void)
{
    return game_data && frame_number - game_seen <= 3u;
}

void plat_options_observe(uint32_t pc, uint32_t app_manager)
{
    uint32_t data, state;

    if (!pc || pc != game_entry || !in_ram(app_manager, APP_DATA + 4u)) return;
    data = mem_r32(app_manager + APP_DATA);
    if (!in_ram(data, OM_ENTRIES + 7u * OM_ENTRY_SIZE)) return;
    state = mem_r32(data + OM_STATE);
    /* só vale depois que o jogo preencheu as escolhas */
    if (mem_r16(data + OM_ENTRIES) != 3u ||
        mem_r16(data + OM_ENTRIES + OM_FRAME_ENTRY * OM_ENTRY_SIZE) != 20u)
        return;
    if (!game_active()) {                      /* acabou de abrir */
        tab = row = 0;
        game_closing = 0;
    }
    game_data = data;
    game_seen = frame_number;
    if (state > OM_STATE_INPUT) game_closing = 1;
}

int plat_options_is_open(void) { return manual_open || game_active(); }

int plat_options_capture_active(void) { return control_capture; }

int plat_options_capture_keyboard(int scancode)
{
    if (!control_capture || control_device != 0u) return 0;
    if (!plat_bindings_set_keyboard(row, scancode)) {
        snprintf(control_status, sizeof control_status, "Reserved key. Choose another.");
        return 0;
    }
    control_capture = 0;
    snprintf(control_status, sizeof control_status, "Keyboard binding saved.");
    return 1;
}

int plat_options_capture_gamepad(int button)
{
    if (!control_capture || control_device != 1u) return 0;
    if (!plat_bindings_set_gamepad(row, button)) {
        snprintf(control_status, sizeof control_status, "Unavailable button. Choose another.");
        return 0;
    }
    control_capture = 0;
    snprintf(control_status, sizeof control_status, "Gamepad binding saved.");
    return 1;
}

void plat_options_capture_cancel(void)
{
    if (!control_capture) return;
    control_capture = 0;
    snprintf(control_status, sizeof control_status, "Binding change cancelled.");
}

static unsigned tabs(PlatTab out[4])
{
    unsigned n = 0;

    if (game_active()) out[n++] = PLAT_TAB_GAME;
    out[n++] = PLAT_TAB_VIDEO;
    out[n++] = PLAT_TAB_COMFORT;
    out[n++] = PLAT_TAB_CONTROLS;
    return n;
}

static PlatTab current_tab(void)
{
    PlatTab list[4];
    unsigned n = tabs(list);

    return list[tab < n ? tab : 0];
}

static unsigned rows_of(PlatTab t)
{
    if (t == PLAT_TAB_GAME) return GAME_ROWS;
    if (t == PLAT_TAB_VIDEO) return sizeof VIDEO_ROWS / sizeof VIDEO_ROWS[0];
    if (t == PLAT_TAB_COMFORT) return sizeof COMFORT_ROWS / sizeof COMFORT_ROWS[0];
    if (t == PLAT_TAB_CONTROLS) return PLAT_OPT_CONTROL_ROWS;
    return 0;
}

static void change(unsigned r, int delta)
{
    PlatTab t = current_tab();

    if (r >= rows_of(t)) return;
    if (t == PLAT_TAB_GAME) {
        unsigned n = mem_r16(entry_addr(r)), v = mem_r16(entry_addr(r) + 2u);
        if (!n || n > 20u || game_closing) return;
        mem_w16(entry_addr(r) + 2u, (uint16_t)((v + n + (unsigned)delta) % n));
    } else {
        plat_setting_step(t == PLAT_TAB_VIDEO ? VIDEO_ROWS[r].setting
                                              : COMFORT_ROWS[r].setting, delta);
    }
}

static void close_screen(void)
{
    control_capture = 0;
    if (game_active()) {
        /* confirma o que está na tela e manda o jogo sair das opções dele */
        uint32_t flags = mem_r32(game_data + OM_FLAGS);
        mem_w32(game_data + OM_FLAGS, (flags & ~3u) | 1u);
        mem_w32(game_data + OM_STATE, OM_STATE_TEARDOWN);
        game_closing = 1;
    }
    manual_open = 0;
}

void plat_options_toggle(void)
{
    if (plat_options_is_open()) close_screen();
    else {
        manual_open = 1;
        tab = row = 0;
    }
}

static void switch_tab(int delta)
{
    PlatTab list[4];
    unsigned n = tabs(list);

    tab = (tab + n + (unsigned)delta) % n;
    row = 0;
}

uint16_t plat_options_filter(uint16_t pressed)
{
    uint16_t edge = (uint16_t)(pressed & ~previous);
    unsigned n;

    previous = pressed;
    if (!plat_options_is_open()) {
        /* o botão que fechou a tela não vaza para o jogo */
        swallow &= pressed;
        return (uint16_t)(pressed & ~swallow);
    }
    swallow = pressed;
    if (control_capture) return 0;
    if (game_closing && !manual_open) return 0;
    n = rows_of(current_tab());
    if (current_tab() == PLAT_TAB_CONTROLS) {
        if (edge & KEY_UP) row = (row + n - 1u) % n;
        else if (edge & KEY_DOWN) row = (row + 1u) % n;
        else if (edge & KEY_LEFT) control_device = 0;
        else if (edge & KEY_RIGHT) control_device = 1;
        else if (edge & KEY_A) start_capture(control_device, row);
        else if (edge & KEY_B) close_screen();
        return 0;
    }
    if (edge & KEY_L) switch_tab(-1);
    else if (edge & KEY_R) switch_tab(1);
    else if (edge & KEY_B) close_screen();
    else if (n && (edge & KEY_UP)) row = (row + n - 1u) % n;
    else if (n && (edge & KEY_DOWN)) row = (row + 1u) % n;
    else if (edge & KEY_LEFT) change(row, -1);
    else if (edge & (KEY_RIGHT | KEY_A)) change(row, 1);
    return 0;
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

void plat_options_click(int x, int y)
{
    PlatTab list[4];
    unsigned n;

    if (!plat_options_is_open() || (game_closing && !manual_open)) return;

    /* Fechar continua disponível mesmo durante a captura de um vínculo. */
    if (inside(x, y, PLAT_OPT_CLOSE_X, PLAT_OPT_CLOSE_Y,
               PLAT_OPT_CLOSE_W, PLAT_OPT_CLOSE_H)) {
        close_screen();
        return;
    }
    if (control_capture) return;

    /* Trocar de aba continua disponível em todas as categorias. */
    n = tabs(list);
    for (unsigned i = 0; i < n; i++) {
        if (inside(x, y, PLAT_OPT_TAB_X + (int)i * PLAT_OPT_TAB_W,
                   PLAT_OPT_TAB_Y, PLAT_OPT_TAB_W, PLAT_OPT_TAB_H)) {
            tab = i;
            row = 0;
            return;
        }
    }

    if (current_tab() == PLAT_TAB_CONTROLS) {
        for (unsigned i = 0; i < PLAT_OPT_CONTROL_ROWS; i++) {
            int cy = PLAT_OPT_ROW_Y + 62 + (int)i * 31;
            if (inside(x, y, 75, cy - 4, 1130, 28)) {
                row = i;
                if (inside(x, y, 315, cy - 5, 300, 28))
                    start_capture(0, i);
                else if (inside(x, y, 705, cy - 5, 300, 28))
                    start_capture(1, i);
                return;
            }
        }
        return;
    }

    for (unsigned i = 0; i < rows_of(current_tab()); i++) {
        if (inside(x, y, PLAT_OPT_ROW_X,
                   PLAT_OPT_ROW_Y + (int)i * PLAT_OPT_ROW_H,
                   PLAT_OPT_ROW_W, PLAT_OPT_ROW_H)) {
            row = i;
            if (x >= PLAT_OPT_LEFT_X)
                change(i, x < PLAT_OPT_LEFT_X + 60 ? -1 : 1);
            return;
        }
    }
}

void plat_options_view(PlatOptionsView *v)
{
    PlatTab t;

    memset(v, 0, sizeof *v);
    v->open = plat_options_is_open();
    if (!v->open) return;
    v->tab_count = tabs(v->tabs);
    v->tab = tab < v->tab_count ? tab : 0;
    t = v->tabs[v->tab];
    v->row_count = rows_of(t);
    v->row = row < v->row_count ? row : 0;
    if (t == PLAT_TAB_CONTROLS) {
        v->control_device = control_device;
        v->control_capture = control_capture;
        snprintf(v->control_status, sizeof v->control_status, "%s", control_status);
        for (unsigned i = 0; i < PLAT_OPT_CONTROL_ROWS; i++) {
            v->control_labels[i] = plat_bindings_action_name(i);
            plat_bindings_keyboard_label(i, v->control_keyboard[i],
                                         sizeof v->control_keyboard[i]);
            plat_bindings_gamepad_label(i, v->control_gamepad[i],
                                        sizeof v->control_gamepad[i]);
        }
        return;
    }
    for (unsigned i = 0; i < v->row_count; i++) {
        const char *value;
        if (t == PLAT_TAB_GAME) {
            unsigned sel = mem_r16(entry_addr(i) + 2u);
            v->labels[i] = GAME_LABELS[i];
            if (i == OM_FRAME_ENTRY) {
                snprintf(v->values[i], sizeof v->values[i], "Type %u", sel % 20u + 1u);
                continue;
            }
            value = sel < 3u && GAME_VALUES[i][sel] ? GAME_VALUES[i][sel] : "?";
        } else if (t == PLAT_TAB_COMFORT && COMFORT_ROWS[i].setting == PLAT_SET_VOLUME) {
            v->labels[i] = COMFORT_ROWS[i].label;
            snprintf(v->values[i], sizeof v->values[i], "%d%%",
                     plat_setting(PLAT_SET_VOLUME) * 10);
            continue;
        } else {
            PlatSetting s = t == PLAT_TAB_VIDEO ? VIDEO_ROWS[i].setting : COMFORT_ROWS[i].setting;
            v->labels[i] = t == PLAT_TAB_VIDEO ? VIDEO_ROWS[i].label : COMFORT_ROWS[i].label;
            value = t == PLAT_TAB_VIDEO ? VIDEO_ROWS[i].values[plat_setting(s)]
                                        : COMFORT_ROWS[i].values[plat_setting(s)];
        }
        snprintf(v->values[i], sizeof v->values[i], "%s", value);
    }
    v->help = t == PLAT_TAB_GAME ? GAME_HELP[v->row]
            : t == PLAT_TAB_VIDEO ? VIDEO_ROWS[v->row].help
            : t == PLAT_TAB_COMFORT ? COMFORT_ROWS[v->row].help : NULL;
}

void plat_options_advance_frame(void) { frame_number++; }
