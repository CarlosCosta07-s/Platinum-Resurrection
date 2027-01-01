#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "map_flow.h"

#define RAM_BASE       0x02000000u
#define RAM_SIZE       0x00010000u
#define FIELD_LOOP     0x02018000u
#define FINISH_MAP     0x02018100u
#define START_MAP      0x02018200u
#define CHANGE_LOC     0x02018300u
#define FIELD_SYSTEM   (RAM_BASE + 0x100u)
#define PROCESS_MGR    (RAM_BASE + 0x300u)
#define MAP_PARENT     (RAM_BASE + 0x400u)
#define FIELD_TASK     (RAM_BASE + 0x500u)
#define LOCATION       (RAM_BASE + 0x600u)
#define NEXT_LOCATION  (RAM_BASE + 0x700u)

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

static void mem_w32(uint32_t address, uint32_t value)
{
    assert(range_ok(address, 4u));
    for (unsigned i = 0; i < 4u; i++)
        ram[address - RAM_BASE + i] = (uint8_t)(value >> (8u * i));
}

static void write_location(uint32_t address, int32_t map, int32_t warp,
                           int32_t x, int32_t z, int32_t direction)
{
    mem_w32(address, (uint32_t)map);
    mem_w32(address + 4u, (uint32_t)warp);
    mem_w32(address + 8u, (uint32_t)x);
    mem_w32(address + 12u, (uint32_t)z);
    mem_w32(address + 16u, (uint32_t)direction);
}

static void prepare_field(void)
{
    memset(ram, 0, sizeof ram);
    mem_w32(FIELD_SYSTEM, PROCESS_MGR);
    mem_w32(PROCESS_MGR, MAP_PARENT);
    mem_w32(FIELD_SYSTEM + 0x10u, FIELD_TASK);
    mem_w32(FIELD_SYSTEM + 0x1Cu, LOCATION);
    mem_w32(FIELD_SYSTEM + 0x68u, 1u);
    mem_w32(FIELD_SYSTEM + 0x70u, 0u); /* Overworld */
    mem_w32(FIELD_SYSTEM + 0xB8u, 0u);
    mem_w32(FIELD_TASK + 0x18u, FIELD_SYSTEM);
    write_location(LOCATION, 100, -1, 6, 9, 1);
}

int main(void)
{
    PlatMapFlowState state;

    prepare_field();
    plat_map_flow_init(FIELD_LOOP, FINISH_MAP, START_MAP, CHANGE_LOC);

    /* FinishMap suspende o mapa e preserva o estado de origem. */
    plat_map_flow_observe(FINISH_MAP, FIELD_TASK, 0u, 10ul);

    /* A solicitação de destino vem depois de FinishMap no fluxo original. */
    write_location(NEXT_LOCATION, 200, 3, 14, 22, 1);
    plat_map_flow_observe(CHANGE_LOC, FIELD_TASK, NEXT_LOCATION, 11ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_STOPPING);
    assert(state.destination_request_count == 1u);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_STOPPING);
    assert(plat_map_flow_is_transitioning());
    assert(state.from.map_header_id == 100);
    assert(state.to.map_header_id == 200);
    assert(state.destination_requested);
    assert(state.finish_map_count == 1u);

    mem_w32(FIELD_SYSTEM + 0x68u, 0u);
    plat_map_flow_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 12ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_STOPPING);
    assert(state.completed_count == 0u);

    /* A Location muda antes da nova instância do mapa ficar pronta. */
    write_location(LOCATION, 200, 3, 14, 22, 1);
    plat_map_flow_observe(START_MAP, FIELD_TASK, 0u, 20ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_STARTING);
    assert(plat_map_flow_is_transitioning());
    assert(state.start_map_count == 1u);

    /* Sem processo pai, ainda não considera a transição concluída. */
    mem_w32(PROCESS_MGR, 0u);
    mem_w32(FIELD_SYSTEM + 0x68u, 1u);
    plat_map_flow_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 21ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_STARTING);
    assert(state.completed_count == 0u);

    /* Só conclui quando o mapa está ativo e o processo pai existe. */
    mem_w32(PROCESS_MGR, MAP_PARENT);
    plat_map_flow_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 22ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_IDLE);
    assert(state.last_kind == PLAT_MAP_FLOW_CHANGED_MAP);
    assert(state.from.map_header_id == 100 && state.to.map_header_id == 200);
    assert(state.to.warp_id == 3 && state.to.x == 14 && state.to.z == 22);
    assert(state.completed_count == 1u);
    assert(!plat_map_flow_is_transitioning());
    assert(state.last_duration_frames == 12ul);

    /* Retorno ao mesmo local (por exemplo, de uma aplicação/batalha) não é
       classificado como entrada em um mapa diferente. */
    mem_w32(FIELD_SYSTEM + 0x68u, 0u);
    mem_w32(FIELD_SYSTEM + 0xB8u, 1u);
    plat_map_flow_observe(FINISH_MAP, FIELD_TASK, 0u, 30ul);
    plat_map_flow_observe(START_MAP, FIELD_TASK, 0u, 34ul);
    mem_w32(FIELD_SYSTEM + 0x68u, 1u);
    plat_map_flow_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 38ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_IDLE);
    assert(state.last_kind == PLAT_MAP_FLOW_RESTARTED_MAP);
    assert(state.completed_count == 2u);
    assert(state.temporary_map_change == 1);

    /* Um warp dentro do mesmo mapa é classificado separadamente. */
    mem_w32(FIELD_SYSTEM + 0x68u, 0u);
    mem_w32(FIELD_SYSTEM + 0xB8u, 0u);
    plat_map_flow_observe(FINISH_MAP, FIELD_TASK, 0u, 40ul);
    write_location(NEXT_LOCATION, 200, 4, 15, 23, 2);
    plat_map_flow_observe(CHANGE_LOC, FIELD_TASK, NEXT_LOCATION, 41ul);
    write_location(LOCATION, 200, 4, 15, 23, 2);
    plat_map_flow_observe(START_MAP, FIELD_TASK, 0u, 45ul);
    mem_w32(FIELD_SYSTEM + 0x68u, 1u);
    plat_map_flow_observe(FIELD_LOOP, FIELD_SYSTEM, 0u, 49ul);
    plat_map_flow_get_state(&state);
    assert(state.last_kind == PLAT_MAP_FLOW_REPOSITIONED);
    assert(state.completed_count == 3u);

    /* Reposicionamento sem FinishMap não cria destino pendente. */
    write_location(NEXT_LOCATION, 300, 2, 1, 2, 0);
    plat_map_flow_observe(CHANGE_LOC, FIELD_TASK, NEXT_LOCATION, 50ul);
    plat_map_flow_get_state(&state);
    assert(state.destination_request_count == 2u);

    /* Chamadas com tarefa ou destino inválido não corrompem o estado. */
    plat_map_flow_observe(CHANGE_LOC, 0x01000000u, NEXT_LOCATION, 60ul);
    plat_map_flow_observe(FINISH_MAP, 0x01000000u, 0u, 61ul);
    plat_map_flow_get_state(&state);
    assert(state.phase == PLAT_MAP_FLOW_IDLE);
    assert(state.destination_request_count == 2u);
    assert(state.finish_map_count == 3u);

    puts("original map transition lifecycle tests: PASS");
    return 0;
}
