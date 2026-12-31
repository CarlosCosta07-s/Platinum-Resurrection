/*
 * A janela do jogo (SDL2): as duas telas, teclado e mouse.
 * O jogo chama window_frame() a cada VBlank; ali desenhamos, lemos a entrada
 * e seguramos o ritmo do DS (59,8 quadros por segundo).
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"

HostInput host_input;

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int fast, fullscreen, mouse_down;

/* na ordem dos bits do DS: A B SELECT START dir. esq. cima baixo R L X Y */
static const SDL_Scancode keys[12][2] = {
    { SDL_SCANCODE_X, 0 }, { SDL_SCANCODE_Z, 0 },
    { SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RSHIFT }, { SDL_SCANCODE_RETURN, 0 },
    { SDL_SCANCODE_RIGHT, 0 }, { SDL_SCANCODE_LEFT, 0 },
    { SDL_SCANCODE_UP, 0 }, { SDL_SCANCODE_DOWN, 0 },
    { SDL_SCANCODE_W, 0 }, { SDL_SCANCODE_Q, 0 },
    { SDL_SCANCODE_S, 0 }, { SDL_SCANCODE_A, 0 },
};

int window_open(void)
{
    if (SDL_Init(SDL_INIT_VIDEO)) return 0;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Rect area = { 0, 0, 1280, 800 };
    SDL_GetDisplayUsableBounds(0, &area);
    int scale = (area.h - 40) / 384;
    if (scale < 1) scale = 1;
    win = SDL_CreateWindow("Platinum Resurrection", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           256 * scale, 384 * scale, SDL_WINDOW_RESIZABLE);
    if (!win) return 0;
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) return 0;
    SDL_RenderSetLogicalSize(ren, 256, 384);     /* mantém a proporção; ajusta o mouse */
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, 256, 384);
    return tex != NULL;
}

int window_active(void) { return win != NULL; }

/* o mouse só toca a tela de baixo */
static void touch_at(int x, int y)
{
    host_input.touching = mouse_down && x >= 0 && x < 256 && y >= 192 && y < 384;
    if (host_input.touching) { host_input.x = x; host_input.y = y - 192; }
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
            if (e.key.keysym.scancode == SDL_SCANCODE_F11 && !e.key.repeat) {
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            }
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) { mouse_down = 1; touch_at(e.button.x, e.button.y); }
            break;
        case SDL_MOUSEMOTION:
            if (mouse_down) touch_at(e.motion.x, e.motion.y);
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) { mouse_down = 0; tapped = 1; }
            break;
        }
    }
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    host_input.keys = 0;
    for (int i = 0; i < 12; i++)
        if (state[keys[i][0]] || (keys[i][1] && state[keys[i][1]])) host_input.keys |= 1u << i;
    fast = state[SDL_SCANCODE_TAB];
}

void window_frame(const uint8_t *rgba)
{
    static Uint64 next;
    static unsigned skipped;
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
    SDL_UpdateTexture(tex, NULL, rgba, 256 * 4);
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
