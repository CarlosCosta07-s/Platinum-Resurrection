#define _POSIX_C_SOURCE 200809L
#include "save_menu.h"
#include "save_store.h"
#include "save_compat.h"

#include <SDL.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>


/* O teste cobre a restauração de arquivo; não usa leitura/escrita de RAM DS. */
uint8_t mem_r8(uint32_t address)
{
    (void)address;
    return 0;
}

void mem_w8(uint32_t address, uint8_t value)
{
    (void)address;
    (void)value;
}

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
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
    uint8_t *payload;
    SaveStoreInfo info;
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

    payload = malloc(SAVE_COMPAT_FLASH_SIZE);
    CHECK(payload != NULL);
    memset(payload, 0x5A, SAVE_COMPAT_FLASH_SIZE);
    CHECK(save_store_write(SAVE_STORE_SLOT_1, payload,
                           SAVE_COMPAT_FLASH_SIZE) == SAVE_STORE_OK);
    free(payload);

    /* O modo de gerenciamento apaga somente após uma segunda confirmação. */
    CHECK(push_key(SDLK_TAB));
    CHECK(push_key(SDLK_DELETE));
    CHECK(push_key(SDLK_RETURN));
    CHECK(push_key(SDLK_TAB));
    CHECK(push_key(SDLK_ESCAPE));
    CHECK(save_menu_run(renderer, 1, &selected) == 0);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_1, &info) == SAVE_STORE_EMPTY);

    /* Restauração funcional do autosave para o slot manual selecionado. */
    payload = malloc(SAVE_COMPAT_FLASH_SIZE);
    CHECK(payload != NULL);
    memset(payload, 0xA5, SAVE_COMPAT_FLASH_SIZE);
    CHECK(save_store_write(SAVE_STORE_AUTOSAVE, payload,
                           SAVE_COMPAT_FLASH_SIZE) == SAVE_STORE_OK);
    free(payload);

    CHECK(push_key(SDLK_TAB));       /* Manage */
    CHECK(push_key(SDLK_DOWN));      /* seleciona o slot 2 */
    CHECK(push_key(SDLK_r));         /* solicita restauração */
    CHECK(push_key(SDLK_RETURN));    /* confirma a substituição */
    CHECK(push_key(SDLK_TAB));       /* Continue */
    CHECK(push_key(SDLK_RETURN));    /* carrega o slot 2 */
    selected = 0;
    CHECK(save_menu_run(renderer, 1, &selected) == 1);
    CHECK(selected == 2u);
    CHECK(save_store_get_info(SAVE_STORE_SLOT_2, &info) == SAVE_STORE_OK);
    CHECK(info.payload_size == SAVE_COMPAT_FLASH_SIZE);

    {
        uint8_t *restored = malloc(SAVE_COMPAT_FLASH_SIZE);
        size_t restored_size = 0;
        CHECK(restored != NULL);
        CHECK(save_store_read(SAVE_STORE_SLOT_2, restored,
                              SAVE_COMPAT_FLASH_SIZE, &restored_size) == SAVE_STORE_OK);
        CHECK(restored_size == SAVE_COMPAT_FLASH_SIZE);
        CHECK(restored[0] == 0xA5u &&
              restored[SAVE_COMPAT_FLASH_SIZE - 1u] == 0xA5u);
        free(restored);
    }

    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    SDL_Quit();
    puts("Native save center navigation and management tests: PASS");
    return 0;
}
