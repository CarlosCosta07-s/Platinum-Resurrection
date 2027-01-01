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

#define FIELD_INPUT_PROCESS  0x02018500u
#define INPUT_RETURN         0x02018700u
#define RUN_INIT_SCRIPT      0x02018600u
#define INIT_RETURN          0x02018800u
#define FIELD_CHECK_SIGN     0x02018900u
#define SIGN_RETURN          0x02018A00u
#define FIELD_CHECK_COORD    0x02018B00u
#define COORD_RETURN         0x02018C00u
#define FIELD_PROCESS_STEP   0x02018D00u
#define STEP_RETURN          0x02018E00u
#define VILLA_FURNITURE      0x02018F00u
#define VILLA_RETURN         0x02019000u
#define BG_EVENT_SCRIPT      0x02019100u
#define BG_EVENT_RETURN      0x02019200u
#define HONEY_TREE_INTERACT  0x02019300u
#define HONEY_TREE_RETURN    0x02019400u
#define TILE_BEHAVIOR_SCRIPT 0x02019500u
#define TILE_BEHAVIOR_RETURN 0x02019600u

static const PlatFieldEventDetailSymbols detail_symbols = {
    FIELD_CHECK_SIGN, FIELD_CHECK_COORD, FIELD_PROCESS_STEP,
    VILLA_FURNITURE, BG_EVENT_SCRIPT, HONEY_TREE_INTERACT,
    TILE_BEHAVIOR_SCRIPT
};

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

static void init_detail_test(void)
{
    memset(ram, 0, sizeof ram);
    plat_field_events_init(FIELD_LOOP, SCRIPT_SET, SCRIPT_START,
                           SCRIPT_CHANGE, SCRIPT_TASK, FIELD_INPUT_PROCESS,
                           RUN_INIT_SCRIPT);
    plat_field_events_set_detail_symbols(&detail_symbols);
}

static void begin_input_context(uint16_t flags, unsigned long frame)
{
    mem_w16(RAM_BASE + 0x2000u, flags);
    mem_w16(RAM_BASE + 0x2004u, 1u);
    mem_w16(RAM_BASE + 0x2006u, 1u);
    plat_field_events_observe_context(FIELD_INPUT_PROCESS,
                                      RAM_BASE + 0x2000u, FIELD_SYSTEM,
                                      INPUT_RETURN, frame);
}

static void expect_kind(PlatFieldEventKind expected, uint16_t script_id,
                        uint32_t object, unsigned long frame)
{
    PlatFieldEventState state;

    plat_field_events_observe(SCRIPT_SET, FIELD_SYSTEM, script_id, object, frame);
    make_script_task(TASK_A, MANAGER_A, script_id, 0u, 1u);
    set_current_task(TASK_A);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, frame + 1u);
    plat_field_events_get_state(&state);
    assert(state.active && state.script_id == script_id);
    assert(state.kind == expected);

    set_current_task(0u);
    plat_field_events_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 0u, frame + 2u);
}

static void test_detail_classification(void)
{
    PlatFieldEventState state;

    init_detail_test();
    begin_input_context(1u, 1ul);
    plat_field_events_observe_context(FIELD_CHECK_SIGN, FIELD_SYSTEM, 0u,
                                      SIGN_RETURN, 2ul);
    expect_kind(PLAT_FIELD_KIND_SIGN, 0x5101u, RAM_BASE + 0x3000u, 3ul);
    plat_field_events_observe_context(SIGN_RETURN, 0u, 0u, 0u, 6ul);
    plat_field_events_observe_context(INPUT_RETURN, 0u, 0u, 0u, 7ul);

    init_detail_test();
    begin_input_context(1u << 6, 10ul);
    plat_field_events_observe_context(FIELD_PROCESS_STEP, FIELD_SYSTEM, 0u,
                                      STEP_RETURN, 11ul);
    plat_field_events_observe_context(FIELD_CHECK_COORD, FIELD_SYSTEM, 0u,
                                      COORD_RETURN, 12ul);
    expect_kind(PLAT_FIELD_KIND_COORDINATE_EVENT, 0x5102u, 0u, 13ul);
    plat_field_events_observe_context(COORD_RETURN, 0u, 0u, 0u, 16ul);
    plat_field_events_observe_context(STEP_RETURN, 0u, 0u, 0u, 17ul);
    plat_field_events_observe_context(INPUT_RETURN, 0u, 0u, 0u, 18ul);

    init_detail_test();
    begin_input_context(1u, 20ul);
    plat_field_events_observe_context(BG_EVENT_SCRIPT, FIELD_SYSTEM, 0u,
                                      BG_EVENT_RETURN, 21ul);
    plat_field_events_observe_context(BG_EVENT_RETURN, 0x5201u, 0u, 0u, 22ul);
    expect_kind(PLAT_FIELD_KIND_BACKGROUND_EVENT, 0x5201u, 0u, 23ul);

    init_detail_test();
    begin_input_context(1u, 30ul);
    plat_field_events_observe_context(HONEY_TREE_INTERACT, FIELD_SYSTEM, 0u,
                                      HONEY_TREE_RETURN, 31ul);
    plat_field_events_observe_context(HONEY_TREE_RETURN, 1u, 0u, 0u, 32ul);
    expect_kind(PLAT_FIELD_KIND_HONEY_TREE, 0x5202u, 0u, 33ul);

    init_detail_test();
    begin_input_context(1u, 40ul);
    plat_field_events_observe_context(TILE_BEHAVIOR_SCRIPT, FIELD_SYSTEM, 0u,
                                      TILE_BEHAVIOR_RETURN, 41ul);
    plat_field_events_observe_context(TILE_BEHAVIOR_RETURN, 0x5203u, 0u, 0u, 42ul);
    expect_kind(PLAT_FIELD_KIND_TILE_BEHAVIOR, 0x5203u, 0u, 43ul);

    init_detail_test();
    begin_input_context(1u, 50ul);
    plat_field_events_observe_context(VILLA_FURNITURE, FIELD_SYSTEM, 0u,
                                      VILLA_RETURN, 51ul);
    expect_kind(PLAT_FIELD_KIND_VILLA_FURNITURE, 0x5204u, 0u, 52ul);
    plat_field_events_observe_context(VILLA_RETURN, 0u, 0u, 0u, 55ul);
    plat_field_events_observe_context(INPUT_RETURN, 0u, 0u, 0u, 56ul);

    init_detail_test();
    begin_input_context(1u << 6, 60ul);
    plat_field_events_observe_context(FIELD_PROCESS_STEP, FIELD_SYSTEM, 0u,
                                      STEP_RETURN, 61ul);
    expect_kind(PLAT_FIELD_KIND_STEP_UPDATE, 0x5205u, 0u, 62ul);
    plat_field_events_observe_context(STEP_RETURN, 0u, 0u, 0u, 65ul);
    plat_field_events_observe_context(INPUT_RETURN, 0u, 0u, 0u, 66ul);

    init_detail_test();
    begin_input_context(1u, 70ul);
    expect_kind(PLAT_FIELD_KIND_MAP_OBJECT, 0x5206u, RAM_BASE + 0x3000u, 71ul);

    /* Um helper sem evento nao pode contaminar a classificacao seguinte. */
    init_detail_test();
    begin_input_context(1u, 80ul);
    plat_field_events_observe_context(BG_EVENT_SCRIPT, FIELD_SYSTEM, 0u,
                                      BG_EVENT_RETURN, 81ul);
    plat_field_events_observe_context(BG_EVENT_RETURN, 0xFFFFu, 0u, 0u, 82ul);
    expect_kind(PLAT_FIELD_KIND_PLAYER_OTHER, 0x5207u, 0u, 83ul);

    plat_field_events_get_state(&state);
    assert(state.kind == PLAT_FIELD_KIND_PLAYER_OTHER);
}

int main(void)
{
    PlatFieldEventState state;

    memset(ram, 0, sizeof ram);
    plat_field_events_init(FIELD_LOOP, SCRIPT_SET, SCRIPT_START,
                           SCRIPT_CHANGE, SCRIPT_TASK, FIELD_INPUT_PROCESS,
                           RUN_INIT_SCRIPT);
    plat_field_events_set_detail_symbols(&detail_symbols);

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
    assert(state.kind == PLAT_FIELD_KIND_MAP_OBJECT);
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
    assert(state.kind == PLAT_FIELD_KIND_AUTOMATIC);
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
    assert(state.kind == PLAT_FIELD_KIND_FRAME_TABLE);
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

    test_detail_classification();

    puts("original field script lifecycle observer tests: PASS");
    return 0;
}
