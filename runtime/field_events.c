#include "field_events.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt.h"

/* Layouts confirmados em include/field/field_system.h, field_task.h e script_manager.h. */
#define RAM_START                    0x02000000u
#define RAM_END                      0x02400000u
#define FIELD_SYSTEM_TASK_OFFSET     0x10u
#define FIELD_TASK_FUNCTION_OFFSET   0x04u
#define FIELD_TASK_ENV_OFFSET        0x0Cu
#define SCRIPT_MANAGER_MAGIC         0x0003643Fu
#define SCRIPT_MANAGER_STATE_OFFSET  0x04u
#define SCRIPT_MANAGER_CONTEXTS      0x09u
#define SCRIPT_MANAGER_ID_OFFSET     0x0Au
#define SCRIPT_MANAGER_MIN_SIZE      0x0Cu
#define PENDING_MAX_AGE              2ul
#define FIELD_INPUT_SIZE             8u
#define INIT_SCRIPT_ON_FRAME_TABLE    1u
#define FIELD_TASK_SYSTEM_OFFSET      0x18u

typedef struct {
    uint32_t field_loop;
    uint32_t script_set;
    uint32_t script_start;
    uint32_t script_change;
    uint32_t script_task;
    uint32_t field_input_process;
    uint32_t run_init_script;
    uint32_t input_return_pc;
    uint32_t init_return_pc;
    uint32_t input_field_system;
    uint32_t init_field_system;
    uint16_t input_flags;
    uint16_t input_pressed_keys;
    uint16_t input_held_keys;
    int input_context_active;
    int init_frame_table_active;
    uint32_t active_task;
    uint32_t active_manager;
    uint32_t pending_object;
    unsigned long pending_frame;
    uint16_t pending_script_id;
    uint16_t pending_input_flags;
    uint16_t pending_pressed_keys;
    uint16_t pending_held_keys;
    PlatFieldScriptOperation pending_operation;
    PlatFieldEventTrigger pending_trigger;
    int pending_valid;
    int trace_enabled;
    PlatFieldEventState state;
} FieldEventTracker;

static FieldEventTracker tracker;

static int in_ram(uint32_t address, uint32_t size)
{
    return size <= RAM_END - RAM_START &&
           address >= RAM_START && address <= RAM_END - size;
}

static const char *operation_name(PlatFieldScriptOperation operation)
{
    switch (operation) {
    case PLAT_FIELD_SCRIPT_SET: return "SET";
    case PLAT_FIELD_SCRIPT_START: return "START";
    case PLAT_FIELD_SCRIPT_CHANGE: return "CHANGE";
    default: return "UNKNOWN";
    }
}

static const char *trigger_name(PlatFieldEventTrigger trigger)
{
    switch (trigger) {
    case PLAT_FIELD_TRIGGER_PLAYER_INPUT: return "player-input";
    case PLAT_FIELD_TRIGGER_FRAME_TABLE: return "frame-table";
    case PLAT_FIELD_TRIGGER_AUTOMATIC: return "automatic";
    default: return "unknown";
    }
}

static uint32_t field_system_for_script_call(PlatFieldScriptOperation operation,
                                             uint32_t owner)
{
    if (operation == PLAT_FIELD_SCRIPT_SET)
        return in_ram(owner, 4u) ? owner : 0u;

    if (!in_ram(owner, FIELD_TASK_SYSTEM_OFFSET + 4u))
        return 0u;

    uint32_t field_system = mem_r32(owner + FIELD_TASK_SYSTEM_OFFSET);
    return in_ram(field_system, 4u) ? field_system : 0u;
}

static void classify_trigger(uint32_t field_system,
                             PlatFieldEventTrigger *trigger,
                             uint16_t *flags, uint16_t *pressed,
                             uint16_t *held)
{
    *trigger = PLAT_FIELD_TRIGGER_AUTOMATIC;
    *flags = 0;
    *pressed = 0;
    *held = 0;

    if (tracker.init_frame_table_active &&
        tracker.init_field_system == field_system) {
        *trigger = PLAT_FIELD_TRIGGER_FRAME_TABLE;
        return;
    }

    if (tracker.input_context_active &&
        tracker.input_field_system == field_system) {
        *trigger = PLAT_FIELD_TRIGGER_PLAYER_INPUT;
        *flags = tracker.input_flags;
        *pressed = tracker.input_pressed_keys;
        *held = tracker.input_held_keys;
    }
}

static void trace_start(unsigned long frame)
{
    if (!tracker.trace_enabled) return;

    printf("[field-event] frame=%lu start script=%u operation=%s object=%s trigger=%s flags=%04X pressed=%04X held=%04X task=%08X manager=%08X\\n",
           frame, (unsigned)tracker.state.script_id,
           operation_name(tracker.state.operation),
           tracker.state.object_bound ? "map-object" : "none",
           trigger_name(tracker.state.trigger),
           tracker.state.input_flags, tracker.state.pressed_keys,
           tracker.state.held_keys, tracker.state.task_address,
           tracker.state.manager_address);
}

static void trace_finish(unsigned long frame)
{
    if (!tracker.trace_enabled) return;

    printf("[field-event] frame=%lu finish script=%u task=%08X\n",
           frame, (unsigned)tracker.state.script_id,
           tracker.state.task_address);
}

static void finish_active(unsigned long frame)
{
    if (!tracker.state.active) return;

    trace_finish(frame);
    tracker.state.active = 0;
    tracker.state.completed_count++;
    tracker.active_task = 0;
    tracker.active_manager = 0;
}

static void observe_script_call(uint32_t pc, uint32_t r0, uint32_t r1,
                                uint32_t r2, unsigned long frame)
{
    PlatFieldScriptOperation operation = PLAT_FIELD_SCRIPT_NONE;

    if (tracker.script_set && pc == tracker.script_set)
        operation = PLAT_FIELD_SCRIPT_SET;
    else if (tracker.script_start && pc == tracker.script_start)
        operation = PLAT_FIELD_SCRIPT_START;
    else if (tracker.script_change && pc == tracker.script_change)
        operation = PLAT_FIELD_SCRIPT_CHANGE;

    if (operation == PLAT_FIELD_SCRIPT_NONE) return;

    tracker.pending_valid = 1;
    tracker.pending_operation = operation;
    tracker.pending_script_id = (uint16_t)r1;
    tracker.pending_object = r2;
    tracker.pending_frame = frame;
    tracker.state.queued_count++;

    uint32_t field_system = field_system_for_script_call(operation, r0);
    classify_trigger(field_system, &tracker.pending_trigger,
                     &tracker.pending_input_flags,
                     &tracker.pending_pressed_keys,
                     &tracker.pending_held_keys);

    if (tracker.trace_enabled) {
        printf("[field-event] frame=%lu queued script=%u operation=%s object=%s trigger=%s flags=%04X pressed=%04X held=%04X owner=%08X\\n",
               frame, (unsigned)tracker.pending_script_id,
               operation_name(operation), r2 ? "map-object" : "none",
               trigger_name(tracker.pending_trigger),
               tracker.pending_input_flags, tracker.pending_pressed_keys,
               tracker.pending_held_keys, r0);
    }
}

static void observe_field_loop(uint32_t field_system, unsigned long frame)
{
    uint32_t task, function, manager;
    uint16_t script_id;
    uint8_t script_state, active_contexts;

    if (!in_ram(field_system, FIELD_SYSTEM_TASK_OFFSET + 4u)) {
        finish_active(frame);
        tracker.pending_valid = 0;
        return;
    }

    task = mem_r32(field_system + FIELD_SYSTEM_TASK_OFFSET);
    if (!in_ram(task, FIELD_TASK_ENV_OFFSET + 4u)) {
        finish_active(frame);
        tracker.pending_valid = 0;
        return;
    }

    function = mem_r32(task + FIELD_TASK_FUNCTION_OFFSET);
    if (tracker.script_task && (function & ~1u) != (tracker.script_task & ~1u)) {
        finish_active(frame);
        tracker.pending_valid = 0;
        return;
    }

    manager = mem_r32(task + FIELD_TASK_ENV_OFFSET);
    if (!in_ram(manager, SCRIPT_MANAGER_MIN_SIZE) ||
        mem_r32(manager) != SCRIPT_MANAGER_MAGIC) {
        finish_active(frame);
        tracker.pending_valid = 0;
        return;
    }

    script_state = mem_r8(manager + SCRIPT_MANAGER_STATE_OFFSET);
    active_contexts = mem_r8(manager + SCRIPT_MANAGER_CONTEXTS);
    script_id = mem_r16(manager + SCRIPT_MANAGER_ID_OFFSET);

    if (tracker.active_task != task || tracker.active_manager != manager) {
        finish_active(frame);
        tracker.active_task = task;
        tracker.active_manager = manager;
        tracker.state.active = 1;
        tracker.state.task_address = task;
        tracker.state.manager_address = manager;
        tracker.state.script_id = script_id;
        tracker.state.script_state = script_state;
        tracker.state.active_contexts = active_contexts;

        if (tracker.pending_valid &&
            frame >= tracker.pending_frame &&
            frame - tracker.pending_frame <= PENDING_MAX_AGE &&
            tracker.pending_script_id == script_id) {
            tracker.state.operation = tracker.pending_operation;
            tracker.state.object_bound = tracker.pending_object != 0;
            tracker.state.trigger = tracker.pending_trigger;
            tracker.state.input_flags = tracker.pending_input_flags;
            tracker.state.pressed_keys = tracker.pending_pressed_keys;
            tracker.state.held_keys = tracker.pending_held_keys;
        } else {
            tracker.state.operation = PLAT_FIELD_SCRIPT_NONE;
            tracker.state.object_bound = 0;
            tracker.state.trigger = PLAT_FIELD_TRIGGER_UNKNOWN;
            tracker.state.input_flags = 0;
            tracker.state.pressed_keys = 0;
            tracker.state.held_keys = 0;
        }
        tracker.pending_valid = 0;
        tracker.state.started_count++;
        trace_start(frame);
        return;
    }

    tracker.state.script_state = script_state;
    tracker.state.active_contexts = active_contexts;
}

void plat_field_events_init(uint32_t field_loop_entry,
                            uint32_t script_set_entry,
                            uint32_t script_start_entry,
                            uint32_t script_change_entry,
                            uint32_t script_task_entry,
                            uint32_t field_input_process_entry,
                            uint32_t run_init_script_entry)
{
    const char *trace = getenv("PLAT_EVENT_TRACE");

    memset(&tracker, 0, sizeof tracker);
    tracker.field_loop = field_loop_entry;
    tracker.script_set = script_set_entry;
    tracker.script_start = script_start_entry;
    tracker.script_change = script_change_entry;
    tracker.script_task = script_task_entry;
    tracker.field_input_process = field_input_process_entry;
    tracker.run_init_script = run_init_script_entry;
    tracker.trace_enabled = trace && trace[0] && strcmp(trace, "0") != 0;
}

void plat_field_events_observe_context(uint32_t pc, uint32_t r0,
                                       uint32_t r1, uint32_t lr,
                                       unsigned long frame)
{
    (void)frame;
    if (!pc) return;

    /* A chamada termina quando o fluxo recompilado volta ao LR capturado. */
    if (tracker.input_context_active && pc == tracker.input_return_pc)
        tracker.input_context_active = 0;
    if (tracker.init_frame_table_active && pc == tracker.init_return_pc)
        tracker.init_frame_table_active = 0;

    if (tracker.field_input_process && pc == tracker.field_input_process &&
        in_ram(r0, FIELD_INPUT_SIZE) && in_ram(r1, 4u)) {
        tracker.input_flags = mem_r16(r0);
        tracker.input_pressed_keys = mem_r16(r0 + 4u);
        tracker.input_held_keys = mem_r16(r0 + 6u);
        tracker.input_field_system = r1;
        tracker.input_return_pc = lr & ~1u;
        tracker.input_context_active = tracker.input_return_pc != 0;
        return;
    }

    if (tracker.run_init_script && pc == tracker.run_init_script &&
        r1 == INIT_SCRIPT_ON_FRAME_TABLE && in_ram(r0, 4u)) {
        tracker.init_field_system = r0;
        tracker.init_return_pc = lr & ~1u;
        tracker.init_frame_table_active = tracker.init_return_pc != 0;
    }
}

void plat_field_events_observe(uint32_t pc, uint32_t r0, uint32_t r1,
                               uint32_t r2, unsigned long frame)
{
    if (!pc) return;

    if (tracker.field_loop && pc == tracker.field_loop) {
        observe_field_loop(r0, frame);
        return;
    }

    observe_script_call(pc, r0, r1, r2, frame);
}

void plat_field_events_get_state(PlatFieldEventState *out)
{
    if (!out) return;
    *out = tracker.state;
}
