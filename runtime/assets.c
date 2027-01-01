/* Leitura mínima de NitroFS, NARC, NCGR, NCLR, NCER e NANR (só o necessário). */
#include "assets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *data; size_t size; } Blob;

static FILE *rom;
static size_t rom_size;
static uint32_t fnt_at, fnt_size, fat_at, fat_size;

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static Blob read_at(uint32_t offset, uint32_t size)
{
    Blob b = {NULL, 0};

    if (!rom || size == 0u || size > (8u << 20) ||
        (size_t)offset > rom_size || (size_t)size > rom_size - (size_t)offset)
        return b;
    b.data = malloc(size);
    if (!b.data) return b;
    if (fseek(rom, (long)offset, SEEK_SET) || fread(b.data, 1, size, rom) != size) {
        free(b.data);
        b.data = NULL;
        return b;
    }
    b.size = size;
    return b;
}

int plat_assets_open(const char *rom_path)
{
    uint8_t header[0x50];
    long file_size;

    if (rom) fclose(rom);
    rom = NULL;
    rom_size = 0u;
    fnt_at = fnt_size = fat_at = fat_size = 0u;
    if (!rom_path) return 0;

    rom = fopen(rom_path, "rb");
    if (!rom || fseek(rom, 0, SEEK_END) != 0 ||
        (file_size = ftell(rom)) < 0 || (unsigned long)file_size > UINT32_MAX) {
        if (rom) fclose(rom);
        rom = NULL;
        return 0;
    }
    rom_size = (size_t)file_size;
    rewind(rom);
    if (rom_size < sizeof header || fread(header, 1, sizeof header, rom) != sizeof header) {
        fclose(rom);
        rom = NULL;
        rom_size = 0u;
        return 0;
    }

    fnt_at = le32(header + 0x40);
    fnt_size = le32(header + 0x44);
    fat_at = le32(header + 0x48);
    fat_size = le32(header + 0x4C);
    if ((size_t)fnt_at > rom_size || (size_t)fnt_size > rom_size - fnt_at ||
        (size_t)fat_at > rom_size || (size_t)fat_size > rom_size - fat_at) {
        fclose(rom);
        rom = NULL;
        rom_size = 0u;
        return 0;
    }
    return 1;
}

/* Procura "a/b/c" na tabela de nomes e devolve o id do arquivo, ou -1. */
static int find_file(const char *path)
{
    Blob fnt = read_at(fnt_at, fnt_size);
    unsigned dir = 0;
    int found = -1;

    while (fnt.data && found < 0) {
        const char *slash = strchr(path, '/');
        size_t want = slash ? (size_t)(slash - path) : strlen(path);
        size_t at;
        unsigned file_id, next = ~0u;

        if ((size_t)dir * 8u + 8u > fnt.size) break;
        at = le32(fnt.data + dir * 8u);
        file_id = le16(fnt.data + dir * 8u + 4u);
        while (at < fnt.size && fnt.data[at]) {
            unsigned len = fnt.data[at] & 0x7Fu, is_dir = fnt.data[at] & 0x80u;
            const uint8_t *name = fnt.data + at + 1u;

            if (at + 1u + len + (is_dir ? 2u : 0u) > fnt.size) break;
            if (len == want && !memcmp(name, path, len) && !is_dir == !slash) {
                if (is_dir) next = le16(name + len) & 0x0FFFu;
                else found = (int)file_id;
                break;
            }
            if (!is_dir) file_id++;
            at += 1u + len + (is_dir ? 2u : 0u);
        }
        if (next == ~0u || !slash) break;
        dir = next;
        path = slash + 1;
    }
    free(fnt.data);
    return found;
}

/* Loads a NitroFS file from the user's ROM. The caller owns the returned bytes. */
uint8_t *plat_assets_load_file(const char *path, size_t *out_size)
{
    Blob entry;
    Blob file;
    uint32_t start;
    uint32_t end;
    int id;

    if (out_size == NULL) return NULL;
    *out_size = 0u;
    if (path == NULL || !rom || fat_size < 8u) return NULL;

    id = find_file(path);
    if (id < 0 || (size_t)id > ((size_t)fat_size - 8u) / 8u) return NULL;

    entry = read_at(fat_at + (uint32_t)id * 8u, 8u);
    if (entry.data == NULL) return NULL;
    start = le32(entry.data);
    end = le32(entry.data + 4u);
    free(entry.data);
    if (end <= start) return NULL;

    file = read_at(start, end - start);
    if (file.data == NULL) return NULL;
    *out_size = file.size;
    return file.data;
}

static Blob unpack_lz10(Blob in)
{
    Blob out = {NULL, 0};
    size_t at = 4, done = 0, size;

    if (in.size < 4u || in.data[0] != 0x10) return in;
    size = le32(in.data) >> 8;
    out.data = size ? malloc(size) : NULL;
    while (out.data && done < size && at < in.size) {
        unsigned flags = in.data[at++];
        for (int bit = 7; bit >= 0 && done < size && at < in.size; bit--) {
            if (flags >> bit & 1u) {
                unsigned len, back;
                if (at + 2u > in.size) break;
                len = (in.data[at] >> 4) + 3u;
                back = ((in.data[at] & 15u) << 8 | in.data[at + 1]) + 1u;
                at += 2u;
                if (back > done) break;
                while (len-- && done < size) { out.data[done] = out.data[done - back]; done++; }
            } else {
                out.data[done++] = in.data[at++];
            }
        }
    }
    free(in.data);
    if (done != size) { free(out.data); out.data = NULL; }
    out.size = out.data ? size : 0;
    return out;
}

static Blob narc_member(const char *path, unsigned member)
{
    Blob none = {NULL, 0}, narc, out = {NULL, 0};
    int id = find_file(path);
    Blob entry;
    uint32_t start, end, btaf, count, btnf, gmif;

    if (id < 0 || (uint32_t)id * 8u + 8u > fat_size) return none;
    entry = read_at(fat_at + (uint32_t)id * 8u, 8u);
    if (!entry.data) return none;
    start = le32(entry.data); end = le32(entry.data + 4);
    free(entry.data);
    if (end <= start) return none;
    narc = read_at(start, end - start);
    if (!narc.data || narc.size < 0x20 || memcmp(narc.data, "NARC", 4)) goto done;
    btaf = 0x10;
    count = le16(narc.data + btaf + 8);
    btnf = btaf + le32(narc.data + btaf + 4);
    if (member >= count || btnf + 8u > narc.size) goto done;
    gmif = btnf + le32(narc.data + btnf + 4) + 8u;
    start = le32(narc.data + btaf + 12u + member * 8u);
    end = le32(narc.data + btaf + 16u + member * 8u);
    if (end <= start || (size_t)gmif + end > narc.size) goto done;
    out.data = malloc(end - start);
    if (out.data) {
        memcpy(out.data, narc.data + gmif + start, end - start);
        out.size = end - start;
        out = unpack_lz10(out);
    }
done:
    free(narc.data);
    return out;
}

/* Primeira seção de um arquivo Nitro (logo após o cabeçalho de 16 bytes). */
static const uint8_t *section(const Blob *b, const char *tag, size_t min)
{
    if (!b->data || b->size < 0x18u + min || memcmp(b->data + 0x10, tag, 4)) return NULL;
    return b->data + 0x18;
}

static void draw_tiles(PlatIcon *icon, const Blob *ncgr, size_t first_byte,
                       const Blob *nclr, unsigned palette,
                       int ox, int oy, int w, int h)
{
    const uint8_t *chr = section(ncgr, "RAHC", 0x18);
    const uint8_t *pal = section(nclr, "TTLP", 0x10);
    const uint8_t *tiles, *colors;
    size_t tile_bytes, color_bytes;

    if (!chr || !pal) return;
    tiles = chr + le32(chr + 0x14);
    colors = pal + le32(pal + 0x0C);
    tile_bytes = (size_t)(ncgr->data + ncgr->size - tiles);
    color_bytes = (size_t)(nclr->data + nclr->size - colors);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t at = first_byte + (size_t)(y / 8 * (w / 8) + x / 8) * 32u +
                        (size_t)(y % 8 * 4 + x % 8 / 2);
            unsigned value, c;
            int dx = ox + x, dy = oy + y;
            uint8_t *p;

            if (at >= tile_bytes || dx < 0 || dy < 0 ||
                dx >= PLAT_ICON_SIZE || dy >= PLAT_ICON_SIZE) continue;
            value = (unsigned)tiles[at] >> (x & 1 ? 4 : 0) & 15u;
            if (!value || (size_t)(palette * 16u + value) * 2u + 2u > color_bytes) continue;
            c = le16(colors + (palette * 16u + value) * 2u);
            p = icon->rgba + (dy * PLAT_ICON_SIZE + dx) * 4;
            p[0] = (uint8_t)((c & 31u) * 255u / 31u);
            p[1] = (uint8_t)((c >> 5 & 31u) * 255u / 31u);
            p[2] = (uint8_t)((c >> 10 & 31u) * 255u / 31u);
            p[3] = 255;
        }
    }
}

#define ITEM_NARC "itemtool/itemdata/item_icon.narc"
#define MENU_NARC "graphic/menu_gra.narc"
/* Posições conferidas na ROM USA Rev 1. */
enum { MENU_ICONS_ANIM = 3, MENU_ICONS_CELL = 4, MENU_ICONS_PAL = 5, MENU_ICONS_CHAR = 6 };

const PlatIcon *plat_assets_item_icon(unsigned icon_member, unsigned palette_member)
{
    static struct { unsigned key; PlatIcon icon; } cache[64];
    static unsigned used, oldest;
    unsigned key = icon_member << 16 | palette_member, slot;
    Blob chr, pal;

    for (slot = 0; slot < used; slot++)
        if (cache[slot].key == key) return &cache[slot].icon;
    chr = narc_member(ITEM_NARC, icon_member);
    pal = narc_member(ITEM_NARC, palette_member);
    if (!chr.data || !pal.data) { free(chr.data); free(pal.data); return NULL; }
    slot = used < 64u ? used++ : oldest++ % 64u;
    memset(&cache[slot].icon, 0, sizeof cache[slot].icon);
    cache[slot].key = key;
    draw_tiles(&cache[slot].icon, &chr, 0, &pal, 0, 0, 0, 32, 32);
    free(chr.data);
    free(pal.data);
    return &cache[slot].icon;
}

#define POKE_ICON_NARC "poketool/icongra/pl_poke_icon.narc"

const PlatIcon *plat_assets_pokemon_icon(unsigned species, unsigned palette)
{
    static struct { unsigned species; PlatIcon icon; } cache[16];
    static unsigned used;
    unsigned slot;
    Blob chr, pal;

    for (slot = 0; slot < used; slot++)
        if (cache[slot].species == species) return &cache[slot].icon;
    if (used >= 16u || palette > 15u) return NULL;
    chr = narc_member(POKE_ICON_NARC, 7u + species);   /* 0-6: paleta e OAM */
    pal = narc_member(POKE_ICON_NARC, 0);
    if (!chr.data || !pal.data) { free(chr.data); free(pal.data); return NULL; }
    memset(&cache[used].icon, 0, sizeof cache[used].icon);
    cache[used].species = species;
    draw_tiles(&cache[used].icon, &chr, 0, &pal, palette, 0, 0, 32, 32);
    free(chr.data);
    free(pal.data);
    return &cache[used++].icon;
}

const PlatIcon *plat_assets_menu_icon(unsigned option, int colored)
{
    static PlatIcon both[2][10];
    static uint8_t state[2][10];   /* 0 = não lido, 1 = pronto, 2 = falhou */
    static const int sizes[3][4][2] = {
        {{8, 8}, {16, 16}, {32, 32}, {64, 64}},
        {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
        {{8, 16}, {8, 32}, {16, 32}, {32, 64}}
    };
    Blob anim, cell, chr, pal;
    const uint8_t *a, *c;

    PlatIcon *icons;
    uint8_t *ready;

    if (option >= 10u) return NULL;
    colored = colored != 0;
    icons = both[colored];
    ready = state[colored];
    if (ready[option]) return ready[option] == 1 ? &icons[option] : NULL;
    ready[option] = 2;
    anim = narc_member(MENU_NARC, MENU_ICONS_ANIM);
    cell = narc_member(MENU_NARC, MENU_ICONS_CELL);
    chr = narc_member(MENU_NARC, MENU_ICONS_CHAR);
    pal = narc_member(MENU_NARC, MENU_ICONS_PAL);
    a = section(&anim, "KNBA", 0x18);
    c = section(&cell, "KBEC", 0x18);
    if (a && c && chr.data && pal.data) {
        /* Três animações por opção; usa o primeiro quadro da primeira. */
        unsigned sequence = option * 3u;
        const uint8_t *seq = a + le32(a + 4) + sequence * 16u;
        if (sequence < le16(a) && seq + 16 <= anim.data + anim.size) {
            const uint8_t *frame = a + le32(a + 8) + le32(seq + 12);
            const uint8_t *data = a + le32(a + 12) + le32(frame);
            unsigned index = data + 2 <= anim.data + anim.size ? le16(data) : ~0u;
            unsigned stride = le16(c + 2) & 1u ? 16u : 8u;
            if (index < le16(c)) {
                const uint8_t *entry = c + le32(c + 4) + index * stride;
                const uint8_t *oams = c + le32(c + 4) + le16(c) * stride + le32(entry + 4);
                unsigned boundary = 32u << le32(c + 8);
                for (unsigned i = le16(entry); i-- > 0;) {
                    const uint8_t *o = oams + i * 6u;
                    unsigned a0, a1, a2, shape;
                    int x, y;
                    if (o + 6 > cell.data + cell.size) continue;
                    a0 = le16(o); a1 = le16(o + 2); a2 = le16(o + 4);
                    shape = a0 >> 14;
                    if (shape > 2u) continue;
                    x = (int)(a1 & 511u); if (x > 255) x -= 512;
                    y = (int)(a0 & 255u); if (y > 127) y -= 256;
                    draw_tiles(&icons[option], &chr, (size_t)(a2 & 1023u) * boundary,
                               &pal, (unsigned)colored, x + PLAT_ICON_SIZE / 2, y + PLAT_ICON_SIZE / 2,
                               sizes[shape][a1 >> 14][0], sizes[shape][a1 >> 14][1]);
                }
                ready[option] = 1;
            }
        }
    }
    free(anim.data); free(cell.data); free(chr.data); free(pal.data);
    return ready[option] == 1 ? &icons[option] : NULL;
}
