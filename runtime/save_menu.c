/*
 * Menu nativo de seleção de save do Platinum Resurrection.
 * Renderizado pelo SDL2 antes de iniciar a execução do jogo.
 */
#include "save_menu.h"

#include <ctype.h>
#include <string.h>

#include "save_store.h"
#include "save_compat.h"

#define MENU_WIDTH 256
#define MENU_HEIGHT 384
#define SLOT_COUNT 4
#define SLOT_X 14
#define SLOT_W 228
#define SLOT_H 43
#define SLOT_GAP 7
#define SLOT_TOP 100

typedef enum {
    MENU_SLOT_EMPTY,
    MENU_SLOT_READY,
    MENU_SLOT_RECOVERABLE,
    MENU_SLOT_CORRUPT,
    MENU_SLOT_INCOMPATIBLE,
    MENU_SLOT_ERROR
} MenuSlotState;

typedef struct {
    MenuSlotState state;
    const char *label;
    SDL_Color color;
    int selectable;
} MenuSlotView;

static const uint8_t *font_glyph(char ch)
{
    static const uint8_t font[128][7] = {
        ['A']={14,17,17,31,17,17,17}, ['B']={30,17,17,30,17,17,30},
        ['C']={14,17,16,16,16,17,14}, ['D']={30,17,17,17,17,17,30},
        ['E']={31,16,16,30,16,16,31}, ['F']={31,16,16,30,16,16,16},
        ['G']={14,17,16,23,17,17,15}, ['H']={17,17,17,31,17,17,17},
        ['I']={14,4,4,4,4,4,14}, ['J']={7,2,2,2,18,18,12},
        ['K']={17,18,20,24,20,18,17}, ['L']={16,16,16,16,16,16,31},
        ['M']={17,27,21,21,17,17,17}, ['N']={17,25,21,19,17,17,17},
        ['O']={14,17,17,17,17,17,14}, ['P']={30,17,17,30,16,16,16},
        ['Q']={14,17,17,17,21,18,13}, ['R']={30,17,17,30,20,18,17},
        ['S']={15,16,16,14,1,1,30}, ['T']={31,4,4,4,4,4,4},
        ['U']={17,17,17,17,17,17,14}, ['V']={17,17,17,17,17,10,4},
        ['W']={17,17,17,21,21,21,10}, ['X']={17,17,10,4,10,17,17},
        ['Y']={17,17,10,4,4,4,4}, ['Z']={31,1,2,4,8,16,31},
        ['0']={14,17,19,21,25,17,14}, ['1']={4,12,4,4,4,4,14},
        ['2']={14,17,1,2,4,8,31}, ['3']={30,1,1,14,1,1,30},
        ['4']={2,6,10,18,31,2,2}, ['5']={31,16,16,30,1,1,30},
        ['6']={14,16,16,30,17,17,14}, ['7']={31,1,2,4,8,8,8},
        ['8']={14,17,17,14,17,17,14}, ['9']={14,17,17,15,1,1,14},
        [':']={0,4,4,0,4,4,0}, ['-']={0,0,0,31,0,0,0},
        ['/']={1,2,2,4,8,8,16}, ['.']={0,0,0,0,0,12,12},
        ['+']={0,4,4,31,4,4,0}, ['>']={16,8,4,2,4,8,16},
        ['<']={1,2,4,8,4,2,1}, ['(']={2,4,8,8,8,4,2},
        [')']={8,4,2,2,2,4,8}, ['!']={4,4,4,4,4,0,4},
        ['_']={0,0,0,0,0,0,31}
    };
    unsigned char value = (unsigned char)toupper((unsigned char)ch);
    if (value >= sizeof font / sizeof font[0]) return NULL;
    return font[value];
}

static void set_color(SDL_Renderer *renderer, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

static void fill_rect(SDL_Renderer *renderer, int x, int y, int w, int h,
                      SDL_Color color)
{
    SDL_Rect rect = {x, y, w, h};
    set_color(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

static void draw_text(SDL_Renderer *renderer, int x, int y, const char *text,
                      unsigned scale, SDL_Color color)
{
    set_color(renderer, color);
    for (; *text; text++) {
        const uint8_t *glyph = font_glyph(*text);
        if (*text == ' ') {
            x += (int)(6u * scale);
            continue;
        }
        if (glyph) {
            for (unsigned row = 0; row < 7; row++) {
                for (unsigned col = 0; col < 5; col++) {
                    if (glyph[row] & (1u << (4u - col))) {
                        SDL_Rect pixel = {
                            x + (int)(col * scale),
                            y + (int)(row * scale),
                            (int)scale, (int)scale
                        };
                        SDL_RenderFillRect(renderer, &pixel);
                    }
                }
            }
        }
        x += (int)(6u * scale);
    }
}

static void draw_centered(SDL_Renderer *renderer, int y, const char *text,
                          unsigned scale, SDL_Color color)
{
    size_t length = strlen(text);
    int width = (int)(length * 6u * scale - scale);
    draw_text(renderer, (MENU_WIDTH - width) / 2, y, text, scale, color);
}

static MenuSlotView query_slot(SaveStoreSlot slot)
{
    SaveStoreInfo info;
    SaveStoreResult result = save_store_get_info(slot, &info);
    MenuSlotView view;

    view.selectable = 0;
    view.state = MENU_SLOT_ERROR;
    view.label = "ERRO DE LEITURA";
    view.color = (SDL_Color){235, 115, 105, 255};

    if (result == SAVE_STORE_EMPTY) {
        view.state = MENU_SLOT_EMPTY;
        view.label = "SLOT VAZIO - NOVO JOGO";
        view.color = (SDL_Color){135, 190, 210, 255};
        view.selectable = 1;
    } else if (result == SAVE_STORE_OK) {
        if (info.payload_size != SAVE_COMPAT_FLASH_SIZE) {
            view.state = MENU_SLOT_INCOMPATIBLE;
            view.label = "FORMATO INCOMPATIVEL";
            view.color = (SDL_Color){235, 155, 90, 255};
        } else if (info.recovered_from_backup) {
            view.state = MENU_SLOT_RECOVERABLE;
            view.label = "BACKUP DE RECUPERACAO";
            view.color = (SDL_Color){245, 196, 92, 255};
            view.selectable = 1;
        } else {
            view.state = MENU_SLOT_READY;
            view.label = "DADOS SALVOS";
            view.color = (SDL_Color){123, 208, 160, 255};
            view.selectable = 1;
        }
    } else if (result == SAVE_STORE_CORRUPT) {
        view.state = MENU_SLOT_CORRUPT;
        view.label = "DADOS CORROMPIDOS";
        view.color = (SDL_Color){235, 105, 105, 255};
    }
    return view;
}

static const char *autosave_status(void)
{
    SaveStoreInfo info;
    SaveStoreResult result = save_store_get_info(SAVE_STORE_AUTOSAVE, &info);
    if (result == SAVE_STORE_EMPTY) return "AINDA NAO EXISTE";
    if (result == SAVE_STORE_CORRUPT) return "DADOS CORROMPIDOS";
    if (result != SAVE_STORE_OK) return "ERRO DE LEITURA";
    if (info.payload_size != SAVE_COMPAT_FLASH_SIZE) return "FORMATO INCOMPATIVEL";
    if (info.recovered_from_backup) return "BACKUP DISPONIVEL";
    return "DADOS SALVOS";
}

static void draw_slot(SDL_Renderer *renderer, unsigned index, int selected,
                      const MenuSlotView *view)
{
    int y = SLOT_TOP + (int)index * (SLOT_H + SLOT_GAP);
    SDL_Color background = selected
        ? (SDL_Color){249, 245, 229, 255}
        : (SDL_Color){222, 234, 241, 255};
    SDL_Color border = selected
        ? (SDL_Color){184, 139, 57, 255}
        : (SDL_Color){108, 145, 166, 255};
    SDL_Color heading = selected
        ? (SDL_Color){29, 57, 77, 255}
        : (SDL_Color){49, 78, 98, 255};

    fill_rect(renderer, SLOT_X, y, SLOT_W, SLOT_H, background);
    fill_rect(renderer, SLOT_X, y, SLOT_W, 1, border);
    fill_rect(renderer, SLOT_X, y + SLOT_H - 1, SLOT_W, 1, border);
    fill_rect(renderer, SLOT_X, y, 1, SLOT_H, border);
    fill_rect(renderer, SLOT_X + SLOT_W - 1, y, 1, SLOT_H, border);

    if (selected) {
        draw_text(renderer, SLOT_X + 9, y + 10, ">", 1,
                  (SDL_Color){177, 130, 48, 255});
        draw_text(renderer, SLOT_X + 23, y + 7,
                  index == 0 ? "SLOT 1" : index == 1 ? "SLOT 2" :
                  index == 2 ? "SLOT 3" : "SLOT 4", 1, heading);
    } else {
        draw_text(renderer, SLOT_X + 12, y + 7,
                  index == 0 ? "SLOT 1" : index == 1 ? "SLOT 2" :
                  index == 2 ? "SLOT 3" : "SLOT 4", 1, heading);
    }
    draw_text(renderer, SLOT_X + 12, y + 25, view->label, 1, view->color);
}

static void draw_menu(SDL_Renderer *renderer, const MenuSlotView views[SLOT_COUNT],
                      const char *autosave, unsigned selected,
                      const char *message)
{
    SDL_Color white = {29, 56, 76, 255};
    SDL_Color muted = {72, 99, 117, 255};
    SDL_Color accent = {85, 131, 158, 255};
    SDL_Color gold = {177, 130, 48, 255};

    fill_rect(renderer, 0, 0, MENU_WIDTH, MENU_HEIGHT,
              (SDL_Color){111, 151, 177, 255});
    fill_rect(renderer, 6, 5, 244, 374, (SDL_Color){37, 76, 103, 255});
    fill_rect(renderer, 8, 7, 240, 370, (SDL_Color){230, 239, 244, 255});
    fill_rect(renderer, 10, 9, 236, 366, (SDL_Color){210, 226, 235, 255});
    fill_rect(renderer, 12, 11, 232, 72, (SDL_Color){238, 244, 247, 255});
    fill_rect(renderer, 12, 11, 232, 1, gold);
    draw_centered(renderer, 18, "PLATINUM", 2, white);
    draw_centered(renderer, 37, "RESURRECTION", 1, accent);
    draw_centered(renderer, 70, "SELECAO DE SAVE", 1, muted);

    for (unsigned i = 0; i < SLOT_COUNT; i++)
        draw_slot(renderer, i, i == selected, &views[i]);

    fill_rect(renderer, 14, 304, 228, 34, (SDL_Color){224, 235, 241, 255});
    fill_rect(renderer, 14, 304, 228, 1, gold);
    draw_text(renderer, 23, 311, "AUTOSAVE", 1, gold);
    draw_text(renderer, 103, 311, autosave, 1, muted);

    if (message && message[0]) {
        draw_centered(renderer, 344, message, 1,
                      (SDL_Color){151, 57, 48, 255});
    } else {
        draw_centered(renderer, 345, "SETAS / W S: NAVEGAR", 1, muted);
    }
    draw_centered(renderer, 359, "ENTER / A: CONTINUAR", 1, white);
    draw_centered(renderer, 373, "ESC / B: SAIR", 1, muted);
    SDL_RenderPresent(renderer);
}

static unsigned move_selection(unsigned selected, int direction)
{
    return (selected + SLOT_COUNT + (direction > 0 ? 1u : SLOT_COUNT - 1u)) % SLOT_COUNT;
}

int save_menu_run(SDL_Renderer *renderer, unsigned initial_slot,
                  unsigned *selected_slot)
{
    MenuSlotView views[SLOT_COUNT];
    const char *auto_status;
    unsigned selected;
    int running = 1;
    char message[40] = "";

    if (!renderer || !selected_slot || initial_slot < 1 || initial_slot > SLOT_COUNT)
        return 0;

    for (unsigned i = 0; i < SLOT_COUNT; i++)
        views[i] = query_slot((SaveStoreSlot)i);
    auto_status = autosave_status();
    selected = initial_slot - 1u;

    while (running) {
        SDL_Event event;
        draw_menu(renderer, views, auto_status, selected, message);
        if (message[0]) message[0] = '\0';

        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_QUIT:
                return 0;
            case SDL_KEYDOWN:
                if (event.key.repeat) break;
                switch (event.key.keysym.sym) {
                case SDLK_UP: case SDLK_w:
                    selected = move_selection(selected, -1);
                    break;
                case SDLK_DOWN: case SDLK_s:
                    selected = move_selection(selected, 1);
                    break;
                case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4:
                    selected = (unsigned)(event.key.keysym.sym - SDLK_1);
                    break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                    if (views[selected].selectable) {
                        *selected_slot = selected + 1u;
                        return 1;
                    }
                    snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                    break;
                case SDLK_ESCAPE:
                    return 0;
                default:
                    break;
                }
                break;
            case SDL_CONTROLLERBUTTONDOWN:
                switch (event.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_DPAD_UP:
                    selected = move_selection(selected, -1);
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                    selected = move_selection(selected, 1);
                    break;
                case SDL_CONTROLLER_BUTTON_A:
                    if (views[selected].selectable) {
                        *selected_slot = selected + 1u;
                        return 1;
                    }
                    snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                    break;
                case SDL_CONTROLLER_BUTTON_B:
                    return 0;
                default:
                    break;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    int y = event.button.y;
                    if (event.button.x >= SLOT_X && event.button.x < SLOT_X + SLOT_W &&
                        y >= SLOT_TOP && y < SLOT_TOP + SLOT_COUNT * (SLOT_H + SLOT_GAP)) {
                        unsigned row = (unsigned)(y - SLOT_TOP) / (SLOT_H + SLOT_GAP);
                        if (row < SLOT_COUNT) {
                            selected = row;
                            if (views[selected].selectable) {
                                *selected_slot = selected + 1u;
                                return 1;
                            }
                            snprintf(message, sizeof message, "SLOT INDISPONIVEL");
                        }
                    }
                }
                break;
            default:
                break;
            }
        }
        SDL_Delay(16);
    }
    return 0;
}
