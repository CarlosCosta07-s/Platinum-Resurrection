/*
 * A janela do jogo (SDL2): as duas telas ou a composição unificada.
 * O jogo chama window_frame() a cada VBlank; ali desenhamos, lemos a entrada
 * e seguramos o ritmo do DS (59,8 quadros por segundo).
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "ui.h"

HostInput host_input;

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int fast, fullscreen, mouse_down;
static int texture_w = 256, texture_h = 384;
static int touch_left, touch_top = 192, touch_width = 256, touch_height = 192;

/* na ordem dos bits do DS: A B SELECT START dir. esq. cima baixo R L X Y */
static const SDL_Scancode keys[12][2] = {
    { SDL_SCANCODE_X, 0 }, { SDL_SCANCODE_Z, 0 },
    { SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RSHIFT }, { SDL_SCANCODE_RETURN, 0 },
    { SDL_SCANCODE_RIGHT, 0 }, { SDL_SCANCODE_LEFT, 0 },
    { SDL_SCANCODE_UP, 0 }, { SDL_SCANCODE_DOWN, 0 },
    { SDL_SCANCODE_W, 0 }, { SDL_SCANCODE_Q, 0 },
    { SDL_SCANCODE_S, 0 }, { SDL_SCANCODE_A, 0 },
};

static int output_scale(int width, int height)
{
    SDL_Rect area = { 0, 0, 1280, 800 };
    int sx, sy, scale;
    SDL_GetDisplayUsableBounds(0, &area);
    sx = (area.w - 40) / width;
    sy = (area.h - 60) / height;
    scale = sx < sy ? sx : sy;
    return scale < 1 ? 1 : scale;
}

int window_open(void)
{
    int scale;
    if (SDL_Init(SDL_INIT_VIDEO)) return 0;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    scale = output_scale(256, 384);
    win = SDL_CreateWindow("Platinum Resurrection", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           256 * scale, 384 * scale, SDL_WINDOW_RESIZABLE);
    if (!win) return 0;
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) return 0;
    SDL_RenderSetLogicalSize(ren, 256, 384);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, 256, 384);
    return tex != NULL;
}

int window_active(void) { return win != NULL; }

/* Ajusta a textura e a área lógica sem recriar a janela nem perder o modo DS. */
static int output_resize(int width, int height)
{
    SDL_Texture *next;
    if (width == texture_w && height == texture_h) return 1;

    next = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                             width, height);
    if (!next) return 0;
    if (tex) SDL_DestroyTexture(tex);
    tex = next;
    texture_w = width;
    texture_h = height;
    SDL_RenderSetLogicalSize(ren, width, height);
    {
        int scale = output_scale(width, height);
        SDL_SetWindowSize(win, width * scale, height * scale);
    }
    /* Um toque iniciado no layout anterior não pode continuar preso. */
    mouse_down = 0;
    host_input.touching = 0;
    return 1;
}

/* O ponteiro sobre a imagem da tela inferior torna-se toque DS (256x192). */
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

static void events(void)
{
    static int tapped;
    SDL_Event e;
    if (tapped) { tapped = 0; touch_at(-1, -1); }
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            SDL_Quit();
            exit(0);
        case SDL_KEYDOWN:
            if (e.key.keysym.scancode == SDL_SCANCODE_F10 && !e.key.repeat) {
                plat_ui_toggle();
            }
            if (e.key.keysym.scancode == SDL_SCANCODE_F11 && !e.key.repeat) {
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            }
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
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
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    host_input.keys = 0;
    for (int i = 0; i < 12; i++)
        if (state[keys[i][0]] || (keys[i][1] && state[keys[i][1]])) host_input.keys |= 1u << i;
    fast = state[SDL_SCANCODE_TAB];
}

void window_frame_ex(const uint8_t *rgba, int width, int height,
                     int touch_x, int touch_y, int touch_w, int touch_h)
{
    static Uint64 next;
    static unsigned skipped;
    if (!rgba || width <= 0 || height <= 0 || touch_w <= 0 || touch_h <= 0) return;
    if (!output_resize(width, height)) return;

    touch_left = touch_x;
    touch_top = touch_y;
    touch_width = touch_w;
    touch_height = touch_h;
    events();
    if (getenv("PLAT_FPS")) {                    /* medir velocidade */
        static Uint64 since;
        static unsigned count;
        Uint64 t = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
        if (!since) since = t;
        count++;
        if (t - since >= 2 * f) {
            fprintf(stderr, "%.1f quadros/s (quadro %lu)\n", count * (double)f / (t - since), hle_frames);
            since = t;
            count = 0;
        }
    }
    if (fast && ++skipped % 6) return;           /* acelerado: desenha 1 em 6 */
    SDL_UpdateTexture(tex, NULL, rgba, width * 4);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    if (fast) { next = 0; return; }

    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    Uint64 frame = (Uint64)(freq / 59.8261);
    if (!next || now > next + 4 * frame) next = now;   /* atrasou: não acumular */
    next += frame;
    while ((now = SDL_GetPerformanceCounter()) < next)
        SDL_Delay((next - now) * 1000 / freq > 2 ? 1 : 0);
}

void window_frame(const uint8_t *rgba)
{
    window_frame_ex(rgba, 256, 384, 0, 192, 256, 192);
}
