/*
 * A janela SDL2: apresentação DS ou widescreen, teclado, controle e mouse.
 * A entrada continua sendo convertida para os botões/toques originais do DS.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "camera.h"
#include "host.h"
#include "quality.h"
#include "prof.h"
#include "ui.h"
#include "options.h"
#include "settings.h"
#include "save_menu.h"
#include "bindings.h"

HostInput host_input;

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_GameController *controller;
static int fast, fullscreen, mouse_down;
static int linear_filter;
static int ignored_scancode = SDL_SCANCODE_UNKNOWN;
static int ignored_gamepad_button = -1;
/* Toque pelo gamepad: cursor no analógico direito, toca com o gatilho direito. */
static int touch_shown, cursor_frames, trigger_left_down, pad_touching;
static int cursor_x = 128 * 256, cursor_y = 96 * 256;   /* DS em ponto fixo 8.8 */
static int texture_w = 256, texture_h = 384;
static int touch_left, touch_top = 192, touch_width = 256, touch_height = 192;

/*
 * Mantém escala inteira sempre que há espaço; quando a resolução interna
 * excede a área útil (por exemplo DS 2x em tela pequena), reduz suavemente
 * a janela para caber sem cortar conteúdo.
 */
static void output_window_size(int width, int height, int *out_w, int *out_h)
{
    SDL_Rect area = { 0, 0, 1280, 800 };
    int max_w, max_h;
    double sx, sy, scale;

    SDL_GetDisplayUsableBounds(0, &area);
    max_w = area.w - 40;
    max_h = area.h - 60;
    if (max_w < 1) max_w = 1;
    if (max_h < 1) max_h = 1;

    sx = (double)max_w / (double)width;
    sy = (double)max_h / (double)height;
    scale = sx < sy ? sx : sy;
    if (scale >= 1.0) {
        int integer_scale = (int)scale;
        scale = integer_scale < 1 ? 1.0 : (double)integer_scale;
    }
    *out_w = (int)((double)width * scale + 0.5);
    *out_h = (int)((double)height * scale + 0.5);
    if (*out_w < 1) *out_w = 1;
    if (*out_h < 1) *out_h = 1;
}

static void apply_texture_filter(void)
{
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear_filter ? "1" : "0");
#if SDL_VERSION_ATLEAST(2, 0, 12)
    if (tex != NULL) {
        SDL_SetTextureScaleMode(tex, linear_filter ? SDL_ScaleModeLinear
                                                   : SDL_ScaleModeNearest);
    }
#endif
}

static void update_title(void)
{
    char title[160];

    snprintf(title, sizeof title, "Platinum Resurrection | %s | %s | %s%s",
             plat_ui_single_enabled() ? "tela única" : "duas telas",
             plat_camera_name(), plat_quality_name(),
             linear_filter ? " | filtro suave" : " | pixel nítido");
    if (win != NULL) SDL_SetWindowTitle(win, title);
}

static void open_controller(int index)
{
    if (controller != NULL || index < 0 || !SDL_IsGameController(index)) return;
    controller = SDL_GameControllerOpen(index);
}

static void find_controller(void)
{
    int i;

    if (controller != NULL) return;
    for (i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) {
            open_controller(i);
            if (controller != NULL) return;
        }
    }
}

int window_open(void)
{
    int window_w, window_h;
    const char *filter = getenv("PLAT_FILTER");

    linear_filter = filter != NULL && strcmp(filter, "linear") == 0;
    apply_texture_filter();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) return 0;
    SDL_GameControllerEventState(SDL_ENABLE);
    find_controller();

    if (plat_ui_single_enabled()) {
        texture_w = PLAT_UI_SINGLE_WIDTH;
        texture_h = PLAT_UI_SINGLE_HEIGHT;
    }
    output_window_size(texture_w, texture_h, &window_w, &window_h);
    win = SDL_CreateWindow("Platinum Resurrection", SDL_WINDOWPOS_CENTERED,
                           SDL_WINDOWPOS_CENTERED, window_w, window_h,
                           SDL_WINDOW_RESIZABLE);
    if (!win) return 0;
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) return 0;
    SDL_RenderSetLogicalSize(ren, texture_w, texture_h);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
                            SDL_TEXTUREACCESS_STREAMING, texture_w, texture_h);
    apply_texture_filter();
    update_title();
    return tex != NULL;
}

int window_active(void) { return win != NULL; }

int window_save_menu(unsigned initial_slot, unsigned *selected_slot)
{
    if (win == NULL || ren == NULL) return 0;
    SDL_RenderSetLogicalSize(ren, 256, 384);
    {
        int result = save_menu_run(ren, initial_slot, selected_slot);
        SDL_RenderSetLogicalSize(ren, texture_w, texture_h);
        return result;
    }
}

/* Ajusta textura e área lógica quando muda a resolução interna ou o layout. */
static int output_resize(int width, int height)
{
    SDL_Texture *next;
    int window_w, window_h;

    if (width == texture_w && height == texture_h) return 1;
    next = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
                             SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!next) return 0;
    if (tex) SDL_DestroyTexture(tex);
    tex = next;
    texture_w = width;
    texture_h = height;
    SDL_RenderSetLogicalSize(ren, width, height);
    apply_texture_filter();

    output_window_size(width, height, &window_w, &window_h);
    SDL_SetWindowSize(win, window_w, window_h);

    /* Um toque iniciado no layout anterior não pode continuar preso. */
    mouse_down = 0;
    host_input.touching = 0;
    return 1;
}

/* O retângulo da tela inferior/painel torna-se toque DS (256x192). */
static void touch_at(int x, int y)
{
    host_input.touching = mouse_down &&
        x >= touch_left && x < touch_left + touch_width &&
        y >= touch_top && y < touch_top + touch_height;
    if (host_input.touching) {
        host_input.x = (unsigned)((x - touch_left) * 256 / touch_width);
        host_input.y = (unsigned)((y - touch_top) * 192 / touch_height);
    }
}

/* Leva as preferências para a janela (fora do fluxo de eventos). */
static void apply_video_settings(void)
{
    int want_full = plat_setting(PLAT_SET_FULLSCREEN);
    int want_linear = plat_setting(PLAT_SET_FILTER);
    int want_single = plat_setting(PLAT_SET_LAYOUT) == 0;

    if (want_full != fullscreen) {
        fullscreen = want_full;
        SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
    if (want_linear != linear_filter) {
        linear_filter = want_linear;
        apply_texture_filter();
        update_title();
    }
    if (want_single != plat_ui_single_enabled()) {
        plat_ui_set_single(want_single);
        update_title();
    }
}

static int turbo_latched;

static int configured_left_deadzone(void)
{
    static const int values[] = {6000, 10000, 16000, 22000};
    int selected = plat_setting(PLAT_SET_STICK_DEADZONE);

    if (selected < 0 || selected >= (int)(sizeof values / sizeof values[0]))
        selected = 2;
    return values[selected];
}

static int configured_cursor_deadzone(void)
{
    static const int values[] = {4000, 8000, 12000, 16000};
    int selected = plat_setting(PLAT_SET_CURSOR_DEADZONE);

    if (selected < 0 || selected >= (int)(sizeof values / sizeof values[0]))
        selected = 1;
    return values[selected];
}

static int configured_cursor_divisor(void)
{
    static const int divisors[] = {64, 40, 28, 20};
    int selected = plat_setting(PLAT_SET_CURSOR_SPEED);

    if (selected < 0 || selected >= (int)(sizeof divisors / sizeof divisors[0]))
        selected = 1;
    return divisors[selected];
}

static void turbo_press(void)
{
    if (plat_setting(PLAT_SET_TURBO_MODE)) turbo_latched = !turbo_latched;
}

static void controller_keys(uint16_t *mask)
{
    Sint16 lx, ly;

    if (controller == NULL) return;
    if (ignored_gamepad_button >= 0 &&
        !SDL_GameControllerGetButton(controller,
            (SDL_GameControllerButton)ignored_gamepad_button))
        ignored_gamepad_button = -1;

    for (unsigned action = 0; action < PLAT_BINDING_ACTION_COUNT; action++) {
        int button = plat_bindings_gamepad(action);
        if (button >= 0 && button != ignored_gamepad_button &&
            SDL_GameControllerGetButton(controller, (SDL_GameControllerButton)button))
            *mask |= (uint16_t)(1u << action);
    }

    /* Analógico esquerdo também movimenta o personagem. */
    lx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    ly = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    {
        int deadzone = configured_left_deadzone();
        if (lx > deadzone) *mask |= 1u << 4;
        if (lx < -deadzone) *mask |= 1u << 5;
        if (ly < -deadzone) *mask |= 1u << 6;
        if (ly > deadzone) *mask |= 1u << 7;
    }
}

int window_touch_shown(void) { return touch_shown; }

int window_touch_cursor(unsigned *x, unsigned *y)
{
    if (cursor_frames <= 0) return 0;
    *x = (unsigned)(cursor_x / 256);
    *y = (unsigned)(cursor_y / 256);
    return 1;
}

static int stick(SDL_GameControllerAxis axis)
{
    int v = SDL_GameControllerGetAxis(controller, axis);
    int deadzone = configured_cursor_deadzone();
    return v > deadzone || v < -deadzone ? v : 0;
}

static void controller_touch(void)
{
    int rx, ry, left, right;

    if (cursor_frames > 0) cursor_frames--;
    if (controller == NULL) return;
    rx = stick(SDL_CONTROLLER_AXIS_RIGHTX);
    ry = stick(SDL_CONTROLLER_AXIS_RIGHTY);
    left = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
    right = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;

    if (left && !trigger_left_down) touch_shown = !touch_shown;
    trigger_left_down = left;

    if (rx || ry) {
        int divisor = configured_cursor_divisor();
        cursor_x += rx / divisor;
        cursor_y += ry / divisor;
        if (cursor_x < 0) cursor_x = 0;
        if (cursor_y < 0) cursor_y = 0;
        if (cursor_x > 255 * 256) cursor_x = 255 * 256;
        if (cursor_y > 191 * 256) cursor_y = 191 * 256;
    }
    if (rx || ry || right) cursor_frames = 120;

    if (right) {
        host_input.touching = 1;
        host_input.x = (unsigned)(cursor_x / 256);
        host_input.y = (unsigned)(cursor_y / 256);
        pad_touching = 1;
    } else if (pad_touching) {
        host_input.touching = 0;
        pad_touching = 0;
    }
}

static void events(void)
{
    static int tapped;
    SDL_Event e;

    if (tapped) { tapped = 0; touch_at(-1, -1); }
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            if (controller != NULL) SDL_GameControllerClose(controller);
            SDL_Quit();
            exit(0);
        case SDL_CONTROLLERDEVICEADDED:
            find_controller();
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (controller != NULL &&
                SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == e.cdevice.which) {
                SDL_GameControllerClose(controller);
                controller = NULL;
                find_controller();
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (plat_options_capture_active()) {
                if (plat_options_capture_gamepad(e.cbutton.button))
                    ignored_gamepad_button = e.cbutton.button;
                break;
            }
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK &&
                plat_ui_single_enabled())
                plat_options_toggle();
            else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK)
                turbo_press();
            break;
        case SDL_KEYDOWN:
            if (plat_options_capture_active()) {
                if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                    plat_options_capture_cancel();
                } else if (!e.key.repeat &&
                           plat_options_capture_keyboard(e.key.keysym.scancode)) {
                    ignored_scancode = e.key.keysym.scancode;
                }
                break;
            }
            if (e.key.keysym.scancode == SDL_SCANCODE_F1 && !e.key.repeat &&
                plat_ui_single_enabled())
                plat_options_toggle();
            if (e.key.keysym.scancode == SDL_SCANCODE_TAB && !e.key.repeat)
                turbo_press();
            if (e.key.keysym.scancode == SDL_SCANCODE_F7 && !e.key.repeat) {
                plat_setting_step(PLAT_SET_SCALE_3D, 1);
                plat_quality_set((unsigned)plat_setting(PLAT_SET_SCALE_3D) + 1u);
                update_title();
            } else if (e.key.keysym.scancode == SDL_SCANCODE_F8 && !e.key.repeat) {
                plat_setting_step(PLAT_SET_FILTER, 1);
            } else if (e.key.keysym.scancode == SDL_SCANCODE_F9 && !e.key.repeat) {
                plat_setting_step(PLAT_SET_CAMERA, 1);
                plat_camera_set((unsigned)plat_setting(PLAT_SET_CAMERA));
                update_title();
            } else if (e.key.keysym.scancode == SDL_SCANCODE_F10 && !e.key.repeat) {
                plat_setting_step(PLAT_SET_LAYOUT, 1);
            } else if (e.key.keysym.scancode == SDL_SCANCODE_C && !e.key.repeat) {
                touch_shown = !touch_shown;
            } else if (e.key.keysym.scancode == SDL_SCANCODE_F11 && !e.key.repeat) {
                plat_setting_step(PLAT_SET_FULLSCREEN, 1);
            }
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
                if (plat_options_is_open() && plat_ui_single_enabled()) {
                    plat_options_click(e.button.x, e.button.y);
                    break;
                }
                mouse_down = 1;
                touch_at(e.button.x, e.button.y);
            }
            break;
        case SDL_MOUSEMOTION:
            if (mouse_down) touch_at(e.motion.x, e.motion.y);
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) {
                mouse_down = 0;
                tapped = 1;
            }
            break;
        }
    }

    {
        const Uint8 *state = SDL_GetKeyboardState(NULL);
        host_input.keys = 0;
        if (ignored_scancode != SDL_SCANCODE_UNKNOWN &&
            !state[ignored_scancode])
            ignored_scancode = SDL_SCANCODE_UNKNOWN;
        for (unsigned action = 0; action < PLAT_BINDING_ACTION_COUNT; action++) {
            for (unsigned slot = 0; slot < 2; slot++) {
                int scancode = plat_bindings_keyboard(action, slot);
                if (scancode != SDL_SCANCODE_UNKNOWN &&
                    scancode != ignored_scancode && state[scancode]) {
                    host_input.keys |= (uint16_t)(1u << action);
                    break;
                }
            }
        }
        controller_keys(&host_input.keys);
        controller_touch();
        if (plat_setting(PLAT_SET_TURBO_MODE)) {
            fast = turbo_latched;
        } else {
            turbo_latched = 0;
            fast = state[SDL_SCANCODE_TAB] ||
                   (controller != NULL && SDL_GameControllerGetButton(
                        controller, SDL_CONTROLLER_BUTTON_RIGHTSTICK));
        }
    }
}

void window_frame_ex(const uint8_t *rgba, int width, int height,
                     int touch_x, int touch_y, int touch_w, int touch_h)
{
    static Uint64 next;
    static unsigned skipped;
    unsigned multiplier = 1;
    unsigned long long present_start, wait_start;

    if (!rgba || width <= 0 || height <= 0 || touch_w <= 0 || touch_h <= 0) return;
    if (!output_resize(width, height)) return;

    touch_left = touch_x;
    touch_top = touch_y;
    touch_width = touch_w;
    touch_height = touch_h;
    events();
    while (plat_setting(PLAT_SET_BACKGROUND) &&
           !(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) {
        SDL_Delay(50);
        events();
        next = 0;
    }
    apply_video_settings();

    {
        static Uint64 since;
        static unsigned count;
        Uint64 t = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
        if (!since) since = t;
        count++;
        if (t - since >= f) {
            double fps = count * (double)f / (t - since);
            if (getenv("PLAT_FPS"))
                fprintf(stderr, "%.1f quadros/s (quadro %lu)\n", fps, hle_frames);
            if (plat_setting(PLAT_SET_SHOW_FPS)) {
                char title[64];
                snprintf(title, sizeof title, "Platinum Resurrection | %.0f fps", fps);
                SDL_SetWindowTitle(win, title);
            }
            since = t;
            count = 0;
        }
    }

    /* Turbo: 2x/3x/4x mostram um quadro a cada n; "sem limite" não espera. */
    if (fast) {
        int speed = plat_setting(PLAT_SET_TURBO_SPEED);
        multiplier = speed >= 3 ? 0u : (unsigned)speed + 2u;
        if (++skipped % (multiplier ? multiplier : 6u)) return;
    }
    present_start = eidos_prof_begin();
    SDL_UpdateTexture(tex, NULL, rgba, width * 4);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    eidos_prof_end(EIDOS_PROF_PRESENT, present_start);
    if (fast && !multiplier) { next = 0; return; }

    wait_start = eidos_prof_begin();
    {
        Uint64 freq = SDL_GetPerformanceFrequency();
        Uint64 now = SDL_GetPerformanceCounter();
        Uint64 frame = (Uint64)(freq / 59.8261);

        if (!next || now > next + 4 * frame) next = now;
        next += frame;
        while ((now = SDL_GetPerformanceCounter()) < next) {
            Uint64 remaining_ms = (next - now) * 1000u / freq;
            if (remaining_ms > 2u) SDL_Delay((Uint32)(remaining_ms - 1u));
            else SDL_Delay(1);
        }
    }
    eidos_prof_end(EIDOS_PROF_WAIT, wait_start);
}

void window_frame(const uint8_t *rgba)
{
    window_frame_ex(rgba, 256, 384, 0, 192, 256, 192);
}
