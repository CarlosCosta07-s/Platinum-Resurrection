/*
 * Substituição visual nativa do menu de pausa de Pokémon Platinum.
 *
 * A lógica de seleção, desbloqueios e callbacks continua sendo executada
 * pela rotina original StartMenu_Main. Este módulo lê a lista e o cursor
 * atuais do jogo e redesenha somente a janela/ícones do menu sobre a tela
 * inferior, mantendo sincronizados os comandos A/B e o direcional do DS.
 *
 * Layout ARM32 validado a partir de FieldTask, StartMenu, Window e Menu:
 * FieldTask.env = +0x0C; StartMenu.menu = +0x20; cursor/state = +0x28/+0x2A;
 * StartMenu.options = +0x30; MenuTemplate.ySize = +0x0A; Menu.cursorPos = +0x15.
 */
#include "native_menu.h"

#include <stddef.h>
#include <string.h>

#include "rt.h"

#define MAIN_RAM_START 0x02000000u
#define MAIN_RAM_END   0x02400000u
#define FIELD_TASK_ENV_OFFSET 0x0Cu
#define START_MENU_MENU_OFFSET 0x20u
#define START_MENU_CURSOR_OFFSET 0x28u
#define START_MENU_STATE_OFFSET 0x2Au
#define START_MENU_OPTIONS_OFFSET 0x30u
#define MENU_TEMPLATE_COUNT_OFFSET 0x0Au
#define MENU_CURSOR_OFFSET 0x15u
#define START_MENU_SELECT_STATE 1u
#define MAX_OPTIONS 7u
#define DS_WIDTH 256u
#define DS_HEIGHT 192u
#define WINDOW_X 158
#define WINDOW_Y 6
#define WINDOW_WIDTH 96
#define ROW_HEIGHT 24
#define MAX_STANDARD_OPTIONS 16u
#define MAX_STANDARD_LABEL 24u
#define MENU_CHOICES_OFFSET 0x00u
#define MENU_WINDOW_OFFSET 0x04u
#define MENU_COLUMNS_OFFSET 0x09u
#define MENU_ROWS_OFFSET 0x0Au
#define MENU_LINE_SPACING_OFFSET 0x0Bu
#define MENU_CURSOR_OFFSET 0x15u
#define MENU_WIDTH_OFFSET 0x16u
#define MENU_X_OFFSET 0x17u
#define MENU_Y_OFFSET 0x18u
#define MENU_LETTER_WIDTH_OFFSET 0x19u
#define MENU_LINE_HEIGHT_OFFSET 0x1Au
#define WINDOW_LAYER_OFFSET 0x04u
#define WINDOW_LEFT_OFFSET 0x05u
#define WINDOW_TOP_OFFSET 0x06u
#define WINDOW_WIDTH_OFFSET 0x07u
#define WINDOW_HEIGHT_OFFSET 0x08u
#define STRING_HEADER_SIZE 8u
#define STRING_MAGIC 0xB6F8D2ECu
#define CHAR_EOS 0xFFFEu
#define CHAR_CR 0xE000u

typedef struct { uint8_t r, g, b; } Color;

typedef struct {
    unsigned count;
    unsigned cursor;
    unsigned columns;
    unsigned rows;
    unsigned screen;
    int x, y, width, height;
    int text_x, text_y;
    unsigned line_height;
    unsigned line_spacing;
    unsigned column_step;
    int suppress_cursor;
    char labels[MAX_STANDARD_OPTIONS][MAX_STANDARD_LABEL];
} StandardMenu;

static uint32_t start_menu_entry;
static uint32_t menu_process_input_entry;
static uint32_t menu_process_input_sound_entry;
static uint8_t option_ids[MAX_OPTIONS];
static unsigned option_count;
static unsigned cursor_position;
static uint64_t frame_number;
static uint64_t last_seen_frame;
static int visible;
static StandardMenu standard_menu;
static uint64_t standard_last_seen_frame;

static int ram_range(uint32_t address, unsigned size)
{
    return address >= MAIN_RAM_START && address <= MAIN_RAM_END &&
           size <= MAIN_RAM_END - address;
}

void plat_native_menu_init(uint32_t entry, uint32_t menu_process_entry,
                           uint32_t menu_process_sound_entry)
{
    start_menu_entry = entry;
    menu_process_input_entry = menu_process_entry;
    menu_process_input_sound_entry = menu_process_sound_entry;
    option_count = 0;
    cursor_position = 0;
    frame_number = 0;
    last_seen_frame = 0;
    visible = 0;
    memset(&standard_menu, 0, sizeof standard_menu);
    standard_last_seen_frame = 0;
}


static char decode_menu_char(uint16_t code)
{
    if (code >= 288u && code <= 297u) return (char)('0' + (code - 288u));
    if (code >= 298u && code <= 323u) return (char)('A' + (code - 298u));
    if (code >= 324u && code <= 349u) return (char)('a' + (code - 324u));
    switch (code) {
    case 428u: return ',';
    case 429u: return '.';
    case 426u: return '!';
    case 427u: return '?';
    case 432u: return '/';
    case 433u: case 434u: return '\'';
    case 440u: return '(';
    case 441u: return ')';
    case 444u: return '+';
    case 445u: return '-';
    case 448u: return '=';
    case 451u: return ':';
    case 452u: return ';';
    case 477u: return ' ';
    case CHAR_CR: return ' ';
    default: return ' ';
    }
}

static int read_menu_string(uint32_t address, char *out, unsigned capacity)
{
    uint16_t max_size, size;
    unsigned i, written = 0;

    if (!out || capacity == 0 || !ram_range(address, STRING_HEADER_SIZE)) return 0;
    max_size = mem_r16(address);
    size = mem_r16(address + 2u);
    if (mem_r32(address + 4u) != STRING_MAGIC ||
        max_size == 0 || max_size > 256u || size >= max_size ||
        !ram_range(address, STRING_HEADER_SIZE + ((unsigned)size + 1u) * 2u))
        return 0;

    for (i = 0; i < size && written + 1u < capacity; i++) {
        uint16_t code = mem_r16(address + STRING_HEADER_SIZE + i * 2u);
        char ch;
        if (code == CHAR_EOS) break;
        ch = decode_menu_char(code);
        if (ch != ' ' || (written != 0 && out[written - 1u] != ' ')) {
            out[written++] = ch;
        }
    }
    while (written && out[written - 1u] == ' ') written--;
    out[written] = '\0';
    return 1;
}

static int standard_menu_is_active(void)
{
    return standard_menu.count != 0 &&
           frame_number - standard_last_seen_frame <= 1u;
}

static void observe_standard_menu(uint32_t address)
{
    StandardMenu next;
    uint32_t choices, window;
    unsigned columns, rows, count;
    unsigned layer, left, top, width, height;
    unsigned i;
    unsigned attributes;

    memset(&next, 0, sizeof next);
    if (!ram_range(address, 0x20u)) goto invalid;

    choices = mem_r32(address + MENU_CHOICES_OFFSET);
    window = mem_r32(address + MENU_WINDOW_OFFSET);
    columns = mem_r8(address + MENU_COLUMNS_OFFSET);
    rows = mem_r8(address + MENU_ROWS_OFFSET);
    count = columns * rows;
    if (columns == 0 || rows == 0 || count == 0 ||
        count > MAX_STANDARD_OPTIONS || !ram_range(choices, count * 8u) ||
        !ram_range(window, 16u))
        goto invalid;

    layer = mem_r8(window + WINDOW_LAYER_OFFSET);
    left = mem_r8(window + WINDOW_LEFT_OFFSET);
    top = mem_r8(window + WINDOW_TOP_OFFSET);
    width = mem_r8(window + WINDOW_WIDTH_OFFSET);
    height = mem_r8(window + WINDOW_HEIGHT_OFFSET);
    if (layer >= 8u || width < 2u || height < 2u ||
        width > 32u || height > 32u ||
        left + width > 32u || top + height > 32u)
        goto invalid;

    next.count = count;
    next.cursor = mem_r8(address + MENU_CURSOR_OFFSET);
    if (next.cursor >= count) goto invalid;
    next.columns = columns;
    next.rows = rows;
    next.screen = layer < 4u ? 0u : 1u;
    next.x = (int)left * 8;
    next.y = (int)top * 8;
    next.width = (int)width * 8;
    next.height = (int)height * 8;
    next.text_x = (int)mem_r8(address + MENU_X_OFFSET);
    next.text_y = (int)mem_r8(address + MENU_Y_OFFSET);
    next.line_height = mem_r8(address + MENU_LINE_HEIGHT_OFFSET);
    if (next.line_height < 7u || next.line_height > 32u) next.line_height = 16u;
    attributes = mem_r8(address + MENU_LINE_SPACING_OFFSET);
    next.line_spacing = attributes & 0x0Fu;
    next.column_step = (unsigned)mem_r8(address + MENU_WIDTH_OFFSET) +
                       2u * (unsigned)mem_r8(address + MENU_LETTER_WIDTH_OFFSET);
    if (next.column_step == 0u) next.column_step = (unsigned)next.width / columns;
    next.suppress_cursor = ((attributes >> 4) & 0x03u) != 0u;

    for (i = 0; i < count; i++) {
        uint32_t entry = mem_r32(choices + i * 8u);
        next.labels[i][0] = '\0';
        if (entry == 0u || entry == 0xFFFFFFFFu) continue;
        if (!read_menu_string(entry, next.labels[i], MAX_STANDARD_LABEL))
            goto invalid;
    }

    standard_menu = next;
    standard_last_seen_frame = frame_number;
    return;

invalid:
    memset(&standard_menu, 0, sizeof standard_menu);
}

void plat_native_menu_observe(uint32_t pc, uint32_t argument0)
{
    uint32_t start_menu, menu_object;
    unsigned count, cursor;

    if (start_menu_entry && pc == start_menu_entry) {
        if (!ram_range(argument0, FIELD_TASK_ENV_OFFSET + 4u)) {
            visible = 0;
            return;
        }

        start_menu = mem_r32(argument0 + FIELD_TASK_ENV_OFFSET);
        if (!ram_range(start_menu, START_MENU_OPTIONS_OFFSET + MAX_OPTIONS)) {
            visible = 0;
            return;
        }

        /* Só substitui a janela enquanto o jogo está no estado de seleção. */
        if (mem_r16(start_menu + START_MENU_STATE_OFFSET) != START_MENU_SELECT_STATE) {
            visible = 0;
            return;
        }

        menu_object = mem_r32(start_menu + START_MENU_MENU_OFFSET);
        if (!ram_range(menu_object, MENU_CURSOR_OFFSET + 1u)) {
            visible = 0;
            return;
        }

        count = mem_r8(menu_object + MENU_TEMPLATE_COUNT_OFFSET);
        cursor = mem_r8(menu_object + MENU_CURSOR_OFFSET);
        if (count == 0 || count > MAX_OPTIONS || cursor >= count) {
            visible = 0;
            return;
        }

        for (unsigned i = 0; i < count; i++) {
            uint8_t option = mem_r8(start_menu + START_MENU_OPTIONS_OFFSET + i);
            if (option > 8u) {
                visible = 0;
                return;
            }
            option_ids[i] = option;
        }

        option_count = count;
        cursor_position = cursor;
        last_seen_frame = frame_number;
        visible = 1;
        return;
    }

    if ((pc == menu_process_input_entry ||
         pc == menu_process_input_sound_entry) &&
        (menu_process_input_entry != 0u || menu_process_input_sound_entry != 0u) &&
        !(visible && frame_number - last_seen_frame <= 1u)) {
        observe_standard_menu(argument0);
    }
}

int plat_native_menu_is_active(void)
{
    return (visible && frame_number - last_seen_frame <= 1u) ||
           standard_menu_is_active();
}

void plat_native_menu_advance_frame(void)
{
    frame_number++;
    if (frame_number - last_seen_frame > 1u) visible = 0;
    if (frame_number - standard_last_seen_frame > 1u)
        memset(&standard_menu, 0, sizeof standard_menu);
}

int plat_native_menu_get_state(unsigned *count, unsigned *cursor,
                               uint8_t *options, unsigned capacity)
{
    if (!(visible && frame_number - last_seen_frame <= 1u) ||
        !count || !cursor ||
        (option_count && (!options || capacity < option_count)))
        return 0;
    *count = option_count;
    *cursor = cursor_position;
    if (option_count) memcpy(options, option_ids, option_count);
    return 1;
}

static void fill_rect(uint8_t *rgba, unsigned width, unsigned height,
                      unsigned scale, int x, int y, int w, int h, Color color)
{
    int left = x * (int)scale;
    int top = y * (int)scale;
    int right = (x + w) * (int)scale;
    int bottom = (y + h) * (int)scale;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > (int)width) right = (int)width;
    if (bottom > (int)height) bottom = (int)height;
    if (left >= right || top >= bottom) return;

    for (int py = top; py < bottom; py++) {
        uint8_t *pixel = rgba + ((size_t)py * width + (unsigned)left) * 4u;
        for (int px = left; px < right; px++, pixel += 4u) {
            pixel[0] = color.r;
            pixel[1] = color.g;
            pixel[2] = color.b;
            pixel[3] = 255;
        }
    }
}

static void outline_rect(uint8_t *rgba, unsigned width, unsigned height,
                         unsigned scale, int x, int y, int w, int h,
                         Color color, int thickness)
{
    for (int i = 0; i < thickness; i++) {
        fill_rect(rgba, width, height, scale, x + i, y + i, w - 2 * i, 1, color);
        fill_rect(rgba, width, height, scale, x + i, y + h - 1 - i, w - 2 * i, 1, color);
        fill_rect(rgba, width, height, scale, x + i, y + i, 1, h - 2 * i, color);
        fill_rect(rgba, width, height, scale, x + w - 1 - i, y + i, 1, h - 2 * i, color);
    }
}

static const uint8_t *glyph(char letter)
{
    static const uint8_t alphabet[26][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
    };
    static const uint8_t digits[10][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
    };
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
    if (letter >= '0' && letter <= '9') return digits[(unsigned)(letter - '0')];
    if (letter == '-') {
        static const uint8_t minus[7] = {0,0,0,31,0,0,0};
        return minus;
    }
    if (letter == '.') {
        static const uint8_t period[7] = {0,0,0,0,0,12,12};
        return period;
    }
    if (letter == '!') {
        static const uint8_t exclamation[7] = {4,4,4,4,4,0,4};
        return exclamation;
    }
    if (letter == '?') {
        static const uint8_t question[7] = {14,17,1,2,4,0,4};
        return question;
    }
    if (letter < 'A' || letter > 'Z') return NULL;
    return alphabet[(unsigned)(letter - 'A')];
}

static void draw_text(uint8_t *rgba, unsigned width, unsigned height,
                      unsigned scale, int x, int y, const char *text,
                      Color color)
{
    for (; *text; text++, x += 5) {
        const uint8_t *rows = glyph(*text);
        if (!rows) continue;
        for (unsigned row = 0; row < 7; row++) {
            for (unsigned col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4u - col))) {
                    fill_rect(rgba, width, height, scale,
                              x + (int)col, y + (int)row, 1, 1, color);
                }
            }
        }
    }
}

static void draw_icon(uint8_t *rgba, unsigned width, unsigned height,
                      unsigned scale, uint8_t option, int x, int y)
{
    const Color outline = {35, 62, 82};
    Color main = {86, 137, 170};
    switch (option) {
    case 0: main = (Color){205, 77, 73}; break;
    case 1: main = (Color){205, 91, 83}; break;
    case 2: main = (Color){180, 132, 75}; break;
    case 3: main = (Color){207, 172, 78}; break;
    case 4: main = (Color){86, 143, 177}; break;
    case 5: main = (Color){127, 143, 151}; break;
    case 6: main = (Color){105, 155, 112}; break;
    case 7: main = (Color){143, 118, 165}; break;
    case 8: main = (Color){143, 132, 112}; break;
    default: break;
    }

    fill_rect(rgba, width, height, scale, x, y, 11, 11, outline);
    fill_rect(rgba, width, height, scale, x + 1, y + 1, 9, 9, main);
    fill_rect(rgba, width, height, scale, x + 2, y + 2, 7, 1,
              (Color){240, 245, 247});
    fill_rect(rgba, width, height, scale, x + 2, y + 8, 7, 1,
              (Color){55, 82, 101});

    if (option == 0 || option == 3 || option == 4) {
        fill_rect(rgba, width, height, scale, x + 5, y + 2, 1, 7,
                  (Color){240, 245, 247});
    } else if (option == 1) {
        fill_rect(rgba, width, height, scale, x + 1, y + 5, 9, 1,
                  (Color){32, 48, 63});
        fill_rect(rgba, width, height, scale, x + 4, y + 4, 3, 3,
                  (Color){244, 247, 248});
    } else if (option == 2) {
        fill_rect(rgba, width, height, scale, x + 3, y + 1, 5, 2,
                  (Color){240, 221, 181});
        fill_rect(rgba, width, height, scale, x + 3, y + 4, 5, 1,
                  (Color){94, 67, 47});
    } else if (option == 5) {
        fill_rect(rgba, width, height, scale, x + 4, y + 4, 3, 3,
                  (Color){232, 238, 241});
    } else if (option == 6) {
        fill_rect(rgba, width, height, scale, x + 3, y + 4, 6, 2,
                  (Color){242, 245, 242});
    }
}

static const char *option_label(uint8_t option)
{
    static const char *labels[] = {
        "POKEDEX", "POKEMON", "BAG", "TRAINER CARD", "SAVE",
        "OPTIONS", "EXIT", "CHAT", "RETIRE"
    };
    return option < sizeof labels / sizeof labels[0] ? labels[option] : "UNKNOWN";
}

void plat_native_menu_render(uint8_t *rgba, unsigned width, unsigned height,
                             unsigned scale)
{
    static const Color shadow = {20, 37, 54};
    static const Color outer = {29, 59, 82};
    static const Color frame = {226, 237, 243};
    static const Color inner = {104, 149, 175};
    static const Color paper = {219, 232, 240};
    static const Color selected = {244, 247, 245};
    static const Color selected_edge = {198, 157, 78};
    static const Color text = {28, 52, 70};
    static const Color muted = {69, 94, 111};
    int panel_height;

    if (!rgba || scale < 1 || scale > 2 || !plat_native_menu_is_active() ||
        width != DS_WIDTH * scale || height != DS_HEIGHT * scale)
        return;

    panel_height = 6 + (int)option_count * ROW_HEIGHT;
    fill_rect(rgba, width, height, scale,
              WINDOW_X + 2, WINDOW_Y + 3, WINDOW_WIDTH, panel_height, shadow);
    fill_rect(rgba, width, height, scale,
              WINDOW_X - 2, WINDOW_Y - 2, WINDOW_WIDTH + 4, panel_height + 4, outer);
    fill_rect(rgba, width, height, scale,
              WINDOW_X - 1, WINDOW_Y - 1, WINDOW_WIDTH + 2, panel_height + 2, frame);
    outline_rect(rgba, width, height, scale,
                 WINDOW_X - 1, WINDOW_Y - 1, WINDOW_WIDTH + 2, panel_height + 2,
                 inner, 1);
    fill_rect(rgba, width, height, scale,
              WINDOW_X + 1, WINDOW_Y + 1, WINDOW_WIDTH - 2, panel_height - 2, paper);

    for (unsigned i = 0; i < option_count; i++) {
        int row_y = WINDOW_Y + 3 + (int)i * ROW_HEIGHT;
        int is_selected = i == cursor_position;
        fill_rect(rgba, width, height, scale,
                  WINDOW_X + 3, row_y, WINDOW_WIDTH - 6, ROW_HEIGHT - 1,
                  is_selected ? selected : paper);
        if (is_selected) {
            outline_rect(rgba, width, height, scale,
                         WINDOW_X + 3, row_y, WINDOW_WIDTH - 6, ROW_HEIGHT - 1,
                         selected_edge, 1);
        } else {
            fill_rect(rgba, width, height, scale,
                      WINDOW_X + 4, row_y + ROW_HEIGHT - 2,
                      WINDOW_WIDTH - 8, 1, frame);
        }

        draw_icon(rgba, width, height, scale, option_ids[i],
                  WINDOW_X + 7, row_y + 6);
        if (is_selected) {
            fill_rect(rgba, width, height, scale,
                      WINDOW_X + 20, row_y + 9, 2, 1, selected_edge);
            fill_rect(rgba, width, height, scale,
                      WINDOW_X + 21, row_y + 8, 1, 3, selected_edge);
        }
        draw_text(rgba, width, height, scale,
                  WINDOW_X + 29, row_y + 8, option_label(option_ids[i]),
                  is_selected ? text : muted);
    }
}


static void draw_text_in_rect(uint8_t *rgba, unsigned width, unsigned height,
                              unsigned scale, int x, int y, const char *text,
                              Color color, int clip_x, int clip_y,
                              int clip_width, int clip_height)
{
    for (; *text; text++, x += 5) {
        const uint8_t *rows = glyph(*text);
        if (!rows || x + 5 <= clip_x || x >= clip_x + clip_width ||
            y + 7 <= clip_y || y >= clip_y + clip_height)
            continue;
        for (unsigned row = 0; row < 7; row++) {
            for (unsigned col = 0; col < 5; col++) {
                int px = x + (int)col;
                int py = y + (int)row;
                if ((rows[row] & (1u << (4u - col))) &&
                    px >= clip_x && px < clip_x + clip_width &&
                    py >= clip_y && py < clip_y + clip_height) {
                    fill_rect(rgba, width, height, scale, px, py, 1, 1, color);
                }
            }
        }
    }
}

void plat_native_menu_render_standard(uint8_t *rgba, unsigned width,
                                      unsigned height, unsigned scale,
                                      int bottom_screen)
{
    static const Color shadow = {20, 37, 54};
    static const Color outer = {29, 59, 82};
    static const Color frame = {226, 237, 243};
    static const Color inner = {104, 149, 175};
    static const Color paper = {219, 232, 240};
    static const Color selected = {244, 247, 245};
    static const Color selected_edge = {198, 157, 78};
    static const Color text = {28, 52, 70};
    static const Color muted = {69, 94, 111};
    const StandardMenu *menu = &standard_menu;
    int x, y, w, h, row_step;
    unsigned column_step;
    unsigned i;

    if (!rgba || scale < 1u || scale > 2u ||
        width != DS_WIDTH * scale || height != DS_HEIGHT * scale ||
        !standard_menu_is_active() ||
        (visible && frame_number - last_seen_frame <= 1u) ||
        menu->screen != (bottom_screen ? 1u : 0u))
        return;

    x = menu->x;
    y = menu->y;
    w = menu->width;
    h = menu->height;
    if (w < 16 || h < 16) return;

    fill_rect(rgba, width, height, scale, x + 2, y + 3, w, h, shadow);
    fill_rect(rgba, width, height, scale, x, y, w, h, outer);
    fill_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4, frame);
    fill_rect(rgba, width, height, scale, x + 4, y + 4, w - 8, h - 8, paper);
    outline_rect(rgba, width, height, scale, x + 2, y + 2, w - 4, h - 4,
                 inner, 1);

    column_step = menu->column_step;
    if (column_step < 16u || column_step > (unsigned)w)
        column_step = (unsigned)w / menu->columns;
    row_step = (int)(menu->line_height + menu->line_spacing);
    if (row_step < 8) row_step = 16;

    for (i = 0; i < menu->count; i++) {
        unsigned column = i / menu->rows;
        unsigned row = i % menu->rows;
        int cell_x = x + (int)column * (int)column_step;
        int cell_y = y + menu->text_y + (int)row * row_step;
        int cell_w = menu->columns > 1u ? (int)column_step : w;
        int cell_h = row_step;
        int is_selected = !menu->suppress_cursor && i == menu->cursor;
        int text_x, text_y;

        if (cell_x < x + 2) cell_x = x + 2;
        if (cell_y < y + 2) cell_y = y + 2;
        if (cell_x >= x + w - 2 || cell_y >= y + h - 2) continue;
        if (cell_x + cell_w > x + w - 2) cell_w = x + w - 2 - cell_x;
        if (cell_y + cell_h > y + h - 2) cell_h = y + h - 2 - cell_y;
        if (cell_w < 5 || cell_h < 1) continue;

        if (is_selected && cell_h > 1) {
            fill_rect(rgba, width, height, scale, cell_x, cell_y,
                      cell_w, cell_h - 1, selected);
            outline_rect(rgba, width, height, scale, cell_x, cell_y,
                         cell_w, cell_h - 1, selected_edge, 1);
        }

        text_x = x + menu->text_x + (int)column * (int)column_step;
        text_y = cell_y + 1;
        if (text_x < cell_x + 2) text_x = cell_x + 2;
        draw_text_in_rect(rgba, width, height, scale, text_x, text_y,
                          menu->labels[i], is_selected ? text : muted,
                          cell_x + 2, cell_y + 1,
                          cell_w - 4, cell_h > 3 ? cell_h - 2 : 1);
    }
}
