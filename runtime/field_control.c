#include "field_control.h"

#include "rt.h"

/* Layout de FieldSystem / FieldProcessManager em pret/pokeplatinum. */
#define FIELD_SYSTEM_PROCESS_MANAGER 0x00u
#define FIELD_SYSTEM_TASK             0x10u
#define FIELD_SYSTEM_RUNNING_MAP      0x68u
#define PROCESS_MANAGER_PAUSE         0x08u
#define FIELD_SYSTEM_REQUIRED_SIZE    (FIELD_SYSTEM_RUNNING_MAP + 4u)
#define PROCESS_MANAGER_REQUIRED_SIZE (PROCESS_MANAGER_PAUSE + 4u)
#define RAM_START                     0x02000000u
#define RAM_END                       0x02400000u
#define OBSERVATION_MAX_AGE           1ul

static uint32_t field_entry;
static uint32_t current_field_system;
static unsigned long last_seen_frame;

static int in_ram(uint32_t address, uint32_t size)
{
    return size <= RAM_END - RAM_START &&
           address >= RAM_START && address <= RAM_END - size;
}

void plat_field_control_init(uint32_t field_process_entry)
{
    field_entry = field_process_entry;
    current_field_system = 0;
    last_seen_frame = 0;
}

void plat_field_control_observe(uint32_t pc, uint32_t field_system,
                                unsigned long frame)
{
    if (!field_entry || pc != field_entry) return;

    current_field_system = in_ram(field_system, FIELD_SYSTEM_REQUIRED_SIZE)
                               ? field_system : 0;
    last_seen_frame = frame;
}

int plat_field_control_can_move(unsigned long frame)
{
    uint32_t process_manager;

    if (!field_entry || !current_field_system || frame < last_seen_frame ||
        frame - last_seen_frame > OBSERVATION_MAX_AGE)
        return 0;

    process_manager = mem_r32(current_field_system + FIELD_SYSTEM_PROCESS_MANAGER);
    if (!in_ram(process_manager, PROCESS_MANAGER_REQUIRED_SIZE)) return 0;

    /* FieldSystem_IsRunningFieldMapInner também exige um processo de mapa. */
    if (!in_ram(mem_r32(process_manager), 4u)) return 0;

    /* Replica o predicado de HandleFieldInput() do jogo original. */
    if (mem_r32(process_manager + PROCESS_MANAGER_PAUSE) != 0u) return 0;
    if (mem_r32(current_field_system + FIELD_SYSTEM_RUNNING_MAP) == 0u) return 0;
    if (mem_r32(current_field_system + FIELD_SYSTEM_TASK) != 0u) return 0;

    return 1;
}
