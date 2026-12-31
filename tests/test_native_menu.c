#define _POSIX_C_SOURCE 200809L
#include "native_menu.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rt.h"

#define RAM_BASE 0x02000000u
#define RAM_SIZE 0x00010000u
static uint8_t ram[RAM_SIZE];

static uint8_t *ram_ptr(uint32_t address, unsigned size)
{
    if (address < RAM_BASE || address - RAM_BASE > RAM_SIZE ||
        size > RAM_SIZE - (address - RAM_BASE)) return NULL;
    return ram + (address - RAM_BASE);
}

uint8_t mem_r8(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 1);
    return p ? p[0] : 0;
}
uint16_t mem_r16(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 2);
    return p ? (uint16_t)(p[0] | ((uint16_t)p[1] << 8)) : 0;
}
uint32_t mem_r32(uint32_t address)
{
    uint8_t *p = ram_ptr(address, 4);
    return p ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24) : 0;
}
void mem_w8(uint32_t address, uint8_t value)
{
    uint8_t *p = ram_ptr(address, 1);
    if (p) p[0] = value;
}
void mem_w16(uint32_t address, uint16_t value)
{
    mem_w8(address, (uint8_t)value);
    mem_w8(address + 1, (uint8_t)(value >> 8));
}
void mem_w32(uint32_t address, uint32_t value)
{
    mem_w16(address, (uint16_t)value);
    mem_w16(address + 2, (uint16_t)(value >> 16));
}

int main(void)
{
    const uint32_t entry = 0x0203AC44u;
    const uint32_t task = RAM_BASE + 0x100u;
    const uint32_t start_menu = RAM_BASE + 0x200u;
    const uint32_t menu_object = RAM_BASE + 0x300u;
    uint8_t options[7] = {0};
    uint8_t framebuffer[256u * 192u * 4u] = {0};
    uint8_t framebuffer_2x[512u * 384u * 4u] = {0};
    unsigned count = 0, cursor = 0;

    plat_native_menu_init(entry);
    mem_w32(task + 0x0Cu, start_menu);
    mem_w32(start_menu + 0x20u, menu_object);
    mem_w16(start_menu + 0x2Au, 1u);
    mem_w8(menu_object + 0x0Au, 4u);
    mem_w8(menu_object + 0x15u, 2u);
    mem_w8(start_menu + 0x30u, 0u);
    mem_w8(start_menu + 0x31u, 1u);
    mem_w8(start_menu + 0x32u, 2u);
    mem_w8(start_menu + 0x33u, 5u);

    plat_native_menu_observe(entry + 4u, task);
    assert(!plat_native_menu_is_active());
    plat_native_menu_observe(entry, task);
    assert(plat_native_menu_is_active());
    assert(plat_native_menu_get_state(&count, &cursor, options, 7u));
    assert(count == 4u && cursor == 2u);
    assert(options[0] == 0u && options[1] == 1u &&
           options[2] == 2u && options[3] == 5u);

    plat_native_menu_render(framebuffer, 256u, 192u, 1u);
    assert(framebuffer[((size_t)10u * 256u + 160u) * 4u + 3u] == 255u);
    assert(framebuffer[((size_t)30u * 256u + 180u) * 4u + 3u] == 255u);
    plat_native_menu_render(framebuffer_2x, 512u, 384u, 2u);
    assert(framebuffer_2x[((size_t)20u * 512u + 320u) * 4u + 3u] == 255u);
    assert(framebuffer_2x[((size_t)60u * 512u + 360u) * 4u + 3u] == 255u);

    plat_native_menu_advance_frame();
    assert(plat_native_menu_is_active());
    plat_native_menu_advance_frame();
    assert(!plat_native_menu_is_active());

    plat_native_menu_observe(entry, task);
    assert(plat_native_menu_is_active());
    mem_w16(start_menu + 0x2Au, 2u);
    plat_native_menu_observe(entry, task);
    assert(!plat_native_menu_is_active());

    puts("Native Platinum start menu replacement tests: PASS");
    return 0;
}
