#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "field_events.h"

#define RAM_BASE       0x02000000u
#define RAM_SIZE       0x00010000u
#define FIELD_LOOP     0x02018000u
#define SCRIPT_SET     0x02018100u
#define SCRIPT_START   0x02018200u
#define SCRIPT_CHANGE  0x02018300u
#define SCRIPT_TASK    0x02018400u
#define FIELD_SYSTEM   (RAM_BASE + 0x100u)
#define TASK_A         (RAM_BASE + 0x400u)
#define TASK_B         (RAM_BASE + 0x500u)
#define MANAGER_A      (RAM_BASE + 0x800u)
#define MANAGER_B      (RAM_BASE + 0x900u)
#define SCRIPT_MAGIC   0x0003643Fu

static uint8_t ram[RAM_SIZE];

static int range_ok(uint32_t address, uint32_t size)
{
    return address >= RAM_BASE && address - RAM_BASE <= RAM_SIZE &&
           size <= RAM_SIZE - (address - RAM_BASE);
}

uint8_t mem_r8(uint32_t address)
{
    return range_ok(address, 1u) ? ram[address - RAM_BASE] : 0;
}

uint16_t mem_r16(uint32_t address)
{
    if (!range_ok(address, 2u)) return 0;
    return (uint16_t)(ram[address - RAM_BASE] |
           ((uint16_t)ram[address - RAM_BASE + 1u] << 8));
}

uint32_t mem_r32(uint32_t address)
{
    if (!range_ok(address, 4u)) return 0;
    return (uint32_t)ram[address - RAM_BASE] |
           ((uint32_t)ram[address - RAM_BASE + 1u] << 8) |
           ((uint32_t)ram[address - RAM_BASE + 2u] << 16) |
           ((uint32_t)ram[address - RAM_BASE + 3u] << 24);
}

static void mem_w8(uint32_t address, uint8_t value)
{
    assert(range_ok(address, 1u));
    ram[address - RAM_BASE] = value;
}

static void mem_w16(uint32_t address, uint16_t value)
{
    mem_w8(address, (uint8_t)value);
    mem_w8(address + 1u, (uint8_t)(value >> 8));
}

static void mem_w32(uint32_t address, uint32_t value)
{
    mem_w16(address, (uint16_t)value);
    mem_w16(address + 2u, (uint16_t)(value >> 16));
}

static void make_script_task(uint32_t task, uint32_t manager, uint16_t id,
                             uint8_t script_state, uint8_t contexts)
{
    mem_w32(task + 0x04u, SCRIPT_TASK | 1u); /* ponteiro de função Thumb */
    mem_w32(task + 0x0Cu, manager);
    mem_w32(task + 0x18u, FIELD_SYSTEM);
    mem_w32(manager, SCRIPT_MAGIC);
    mem_w8(manager + 0x04u, script_state);
    mem_w8(manager + 0x09u, contexts);
    mem_w16(manager + 0x0Au, id);
}

static void set_current_task(uint32_t task)
{
    mem_w32(FIELD_SYSTEM + 0x10u, task);
}

int main(void)
{
    PlatFieldEventState state;

    memset(ram, 0, sizeof ram);
    plat_field_events_init(FIELD_LOOP, SCRIPT_SET, SCRIPT_START,
                           SCRIPT_CHANGE, SCRIPT_TASK, 0x02018500u,
                           0x02018600u);

    /*
     * O A foi processado por FieldInput_Process: bit 0 = interact,
     * pressedKeys e heldKeys permanecem os bits originais do DS.
     */
    mem_w16(RAM_BASE + 0x2000u, 1u);
    mem_w16(RAM_BASE + 0x2004u, 1u);
    mem_w16(RAM_BASE + 0x2006u, 1u);
    plat_field_events_observe_context(0x02018500u, RAM_BASE + 0x2000u,
                                      FIELD_SYSTEM, 0x02018700u, 9ul);

    /* Set inicia um script associado a um objeto do mapa, como um NPC. */
    plat_field_events_observe(SCRIPT_SET, FIELD_SYSTEM, 0x1234u,
                              RAM_BASE + 0x3000u, 10ul);
    plat_field_events_observe_context(0x02018700u, 0u, 0u, 0u, 10ul);
    plat_field_events_get_state(&state);
    assert(state.queued_count == 1u && state.started_count == 0u);

    make_script_task(TASK_A, MANAGER_A, 0x1234u, 1u, 1u);
    set_current_task(TASK_A);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 11ul);
    plat_field_events_get_state(&state);
    assert(state.active && state.script_id == 0x1234u);
    assert(state.operation == PLAT_FIELD_SCRIPT_SET && state.object_bound);
    assert(state.trigger == PLAT_FIELD_TRIGGER_PLAYER_INPUT);
    assert(state.input_flags == 1u);
    assert(state.pressed_keys == 1u && state.held_keys == 1u);
    assert(state.script_state == 1u && state.active_contexts == 1u);
    assert(state.started_count == 1u && state.completed_count == 0u);

    /* Mudanças de estado são observadas sem executar ou alterar o script. */
    mem_w8(MANAGER_A + 0x04u, 2u);
    mem_w8(MANAGER_A + 0x09u, 2u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 12ul);
    plat_field_events_get_state(&state);
    assert(state.script_state == 2u && state.active_contexts == 2u);

    /* Change substitui o script ativo. */
    plat_field_events_observe(SCRIPT_CHANGE, TASK_A, 0x2222u, 0u, 13ul);
    make_script_task(TASK_A, MANAGER_B, 0x2222u, 0u, 1u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 14ul);
    plat_field_events_get_state(&state);
    assert(state.active && state.script_id == 0x2222u);
    assert(state.operation == PLAT_FIELD_SCRIPT_CHANGE);
    assert(state.started_count == 2u && state.completed_count == 1u);

    /* Start encadeia outro script em uma nova tarefa, sem objeto associado. */
    plat_field_events_observe(SCRIPT_START, TASK_A, 0x3333u, 0u, 15ul);
    make_script_task(TASK_B, MANAGER_A, 0x3333u, 0u, 1u);
    set_current_task(TASK_B);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 16ul);
    plat_field_events_get_state(&state);
    assert(state.active && state.script_id == 0x3333u);
    assert(state.operation == PLAT_FIELD_SCRIPT_START && !state.object_bound);
    assert(state.trigger == PLAT_FIELD_TRIGGER_AUTOMATIC);
    assert(state.started_count == 3u && state.completed_count == 2u);
    assert(state.queued_count == 3u);

    /* O fim da tarefa fecha a execução observada. */
    set_current_task(0u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 17ul);
    plat_field_events_get_state(&state);
    assert(!state.active && state.completed_count == 3u);

    /*
     * A tabela de eventos por quadro tem prioridade sobre os comandos do
     * jogador: RunInitScript(type=1) chama ScriptManager_Set antes de retornar.
     */
    plat_field_events_observe_context(0x02018600u, FIELD_SYSTEM, 0u,
                                      0x02018800u, 19ul);
    plat_field_events_observe_context(0x02018600u, FIELD_SYSTEM, 1u,
                                      0x02018800u, 20ul);
    plat_field_events_observe(SCRIPT_SET, FIELD_SYSTEM, 0x4444u, 0u, 20ul);
    make_script_task(TASK_A, MANAGER_B, 0x4444u, 0u, 1u);
    set_current_task(TASK_A);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 21ul);
    plat_field_events_get_state(&state);
    assert(state.active && state.script_id == 0x4444u);
    assert(state.trigger == PLAT_FIELD_TRIGGER_FRAME_TABLE);
    assert(state.operation == PLAT_FIELD_SCRIPT_SET && !state.object_bound);
    assert(state.started_count == 4u && state.completed_count == 3u);
    plat_field_events_observe_context(0x02018800u, 1u, 0u, 0u, 21ul);
    set_current_task(0u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 22ul);
    plat_field_events_get_state(&state);
    assert(!state.active && state.completed_count == 4u);

    /* Tarefas desconhecidas e ponteiros inválidos não viram scripts. */
    mem_w32(FIELD_SYSTEM + 0x10u, 0x01000000u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, 23ul);
    plat_field_events_get_state(&state);
    assert(!state.active && state.started_count == 4u);

    puts("original field script lifecycle observer tests: PASS");
    return 0;
}
