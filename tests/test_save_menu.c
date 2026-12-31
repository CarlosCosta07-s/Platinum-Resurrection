#define _POSIX_C_SOURCE 200809L
#include "save_menu.h"
#include "save_store.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int push_key(SDL_Keycode key)
{
    SDL_Event event;
    memset(&event, 0, sizeof event);
    event.type = SDL_KEYDOWN;
    event.key.state = SDL_PRESSED;
    event.key.repeat = 0;
    event.key.keysym.sym = key;
    return SDL_PushEvent(&event) == 1;
}

int main(void)
{
    char directory[] = "/tmp/platinum-save-menu-XXXXXX";
    SDL_Surface *surface;
    SDL_Renderer *renderer;
    unsigned selected = 1;

    CHECK(setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    CHECK(mkdtemp(directory) != NULL);
    CHECK(save_store_init(directory) == SAVE_STORE_OK);

    surface = SDL_CreateRGBSurfaceWithFormat(0, 256, 384, 32,
                                             SDL_PIXELFORMAT_RGBA32);
    CHECK(surface != NULL);
    renderer = SDL_CreateSoftwareRenderer(surface);
    CHECK(renderer != NULL);

    CHECK(push_key(SDLK_DOWN));
    CHECK(push_key(SDLK_RETURN));
    CHECK(save_menu_run(renderer, 1, &selected) == 1);
    CHECK(selected == 2);

    CHECK(push_key(SDLK_3));
    CHECK(push_key(SDLK_RETURN));
    CHECK(save_menu_run(renderer, 1, &selected) == 1);
    CHECK(selected == 3);

    CHECK(push_key(SDLK_ESCAPE));
    CHECK(save_menu_run(renderer, 2, &selected) == 0);

    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    SDL_Quit();
    puts("Native save menu navigation tests: PASS");
    return 0;
}
