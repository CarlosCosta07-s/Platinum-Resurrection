/* Carrega a ROM do usuário e prepara o ARM9 na RAM, como o DS faria. */
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"

const uint8_t *rom_data;
uint32_t rom_size;

static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Descompressão LZ "de trás para frente" do SDK (a mesma de extract_rom.py). */
static uint32_t blz(uint8_t *buf, uint32_t len, uint32_t max)
{
    uint32_t lengths = u32(buf + len - 8), extra = u32(buf + len - 4);
    uint32_t header = lengths >> 24, packed = lengths & 0xFFFFFF;
    if (!extra) return len;
    if (len + extra > max || packed > len || header > len) return 0;
    uint32_t src = len - header, dst = len + extra, stop = len - packed;
    while (src > stop) {
        uint32_t flags = buf[--src];
        for (int i = 0; i < 8 && src > stop; i++, flags <<= 1) {
            if (flags & 0x80) {
                src -= 2;
                uint32_t pair = buf[src] | buf[src + 1] << 8;
                uint32_t count = (pair >> 12) + 3, disp = (pair & 0xFFF) + 3;
                while (count--) { dst--; buf[dst] = buf[dst + disp]; }
            } else {
                buf[--dst] = buf[--src];
            }
        }
    }
    return len + extra;
}

/* SDL_RWops entende caminhos com acento também no Windows. */
int rom_load(const char *path)
{
    size_t n = 0;
    uint8_t *data = SDL_LoadFile(path, &n);
    if (!data) return 0;
    if (n < 0x4000 || n > 0x10000000u || memcmp(data + 12, "CPUE", 4) || data[0x1E] != 1) {
        SDL_free(data);
        return 0;                       /* só Platinum USA Rev 1 */
    }
    rom_data = data;
    rom_size = (uint32_t)n;
    return 1;
}

int rom_unpack_arm9(uint8_t *out, uint32_t max)
{
    uint32_t off = u32(rom_data + 0x20), ram = u32(rom_data + 0x28), size = u32(rom_data + 0x2C);
    if (off > rom_size || size > rom_size - off || size > max) return 0;
    memcpy(out, rom_data + off, size);
    for (uint32_t p = 28; p + 8 <= size; p += 4) {
        if (u32(out + p) != 0xDEC00621u || u32(out + p + 4) != 0x2106C0DEu) continue;
        uint32_t params = p - 28, end = u32(out + params + 20);
        if (!end) return 1;
        uint32_t cut = end - ram;
        if (cut < 8 || cut > size) return 0;
        uint32_t tail = size - cut;
        uint8_t *rest = malloc(tail + 1);
        if (!rest) return 0;
        memcpy(rest, out + cut, tail);
        uint32_t full = blz(out, cut, max - tail);
        if (full) memcpy(out + full, rest, tail);
        free(rest);
        if (!full) return 0;
        memset(out + params + 20, 0, 4);        /* o crt0 não deve repetir */
        return 1;
    }
    return 0;
}
