#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "field_control.h"

#define RAM_BASE 0x02000000u
#define RAM_SIZE 0x00010000u
#define FIELD_ENTRY 0x0203A000u
#define FIELD_SYSTEM (RAM_BASE + 0x100u)
#define PROCESS_MANAGER (RAM_BASE + 0x800u)

static uint8_t ram[RAM_SIZE];

uint32_t mem_r32(uint32_t address)
{
    uint32_t offset;
    if (address < RAM_BASE) return 0;
    offset = address - RAM_BASE;
    if (offset > RAM_SIZE - 4u) return 0;
    return (uint32_t)ram[offset] |
           ((uint32_t)ram[offset + 1u] << 8) |
           ((uint32_t)ram[offset + 2u] << 16) |
           ((uint32_t)ram[offset + 3u] << 24);
}

static void mem_w32(uint32_t address, uint32_t value)
{
    uint32_t offset = address - RAM_BASE;
    assert(address >= RAM_BASE && offset <= RAM_SIZE - 4u);
    ram[offset] = (uint8_t)value;
    ram[offset + 1u] = (uint8_t)(value >> 8);
    ram[offset + 2u] = (uint8_t)(value >> 16);
    ram[offset + 3u] = (uint8_t)(value >> 24);
}

static void prepare_free_field(void)
{
    memset(ram, 0, sizeof ram);
    mem_w32(FIELD_SYSTEM, PROCESS_MANAGER);
    mem_w32(PROCESS_MANAGER, RAM_BASE + 0xA00u); /* active map process */
    mem_w32(FIELD_SYSTEM + 0x10u, 0u); /* no FieldTask */
    mem_w32(FIELD_SYSTEM + 0x68u, 1u); /* runningFieldMap */
    mem_w32(PROCESS_MANAGER + 0x08u, 0u); /* not paused */
}

int main(void)
{
    plat_field_control_init(FIELD_ENTRY);
    prepare_free_field();

    /* Só a rotina de campo correta pode atualizar o contexto observado. */
    plat_field_control_observe(FIELD_ENTRY + 4u, FIELD_SYSTEM, 10ul);
    assert(!plat_field_control_can_move(10ul));

    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 10ul);
    assert(plat_field_control_can_move(10ul));
    assert(plat_field_control_can_move(11ul));
    assert(!plat_field_control_can_move(12ul)); /* observação expirada */

    /* As três condições são idênticas às verificadas pelo jogo original. */
    mem_w32(PROCESS_MANAGER + 0x08u, 1u); /* processManager->pause */
    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 20ul);
    assert(!plat_field_control_can_move(20ul));

    mem_w32(PROCESS_MANAGER + 0x08u, 0u);
    mem_w32(FIELD_SYSTEM + 0x68u, 0u); /* !runningFieldMap */
    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 21ul);
    assert(!plat_field_control_can_move(21ul));

    mem_w32(FIELD_SYSTEM + 0x68u, 1u);
    mem_w32(FIELD_SYSTEM + 0x10u, RAM_BASE + 0x900u); /* FieldTask ativo */
    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 22ul);
    assert(!plat_field_control_can_move(22ul));

    /* Ponteiros fora da RAM nunca autorizam a injeção de movimento. */
    plat_field_control_observe(FIELD_ENTRY, 0x01000000u, 23ul);
    assert(!plat_field_control_can_move(23ul));
    mem_w32(FIELD_SYSTEM, 0x01000000u);
    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 24ul);
    assert(!plat_field_control_can_move(24ul));

    mem_w32(FIELD_SYSTEM, PROCESS_MANAGER);
    mem_w32(PROCESS_MANAGER, 0u); /* mapa não possui processo pai ativo */
    plat_field_control_observe(FIELD_ENTRY, FIELD_SYSTEM, 25ul);
    assert(!plat_field_control_can_move(25ul));

    puts("original field movement gate test: PASS");
    return 0;
}
