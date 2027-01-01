#ifndef PLAT_FIELD_EVENTS_H
#define PLAT_FIELD_EVENTS_H

#include <stdint.h>

typedef enum {
    PLAT_FIELD_SCRIPT_NONE = 0,
    PLAT_FIELD_SCRIPT_SET,
    PLAT_FIELD_SCRIPT_START,
    PLAT_FIELD_SCRIPT_CHANGE
} PlatFieldScriptOperation;

typedef enum {
    PLAT_FIELD_TRIGGER_UNKNOWN = 0,
    PLAT_FIELD_TRIGGER_PLAYER_INPUT,
    PLAT_FIELD_TRIGGER_FRAME_TABLE,
    PLAT_FIELD_TRIGGER_AUTOMATIC
} PlatFieldEventTrigger;

typedef struct {
    int active;
    uint16_t script_id;
    uint8_t script_state;
    uint8_t active_contexts;
    int object_bound;
    PlatFieldScriptOperation operation;
    PlatFieldEventTrigger trigger;
    uint16_t input_flags;
    uint16_t pressed_keys;
    uint16_t held_keys;
    uint32_t task_address;
    uint32_t manager_address;
    uint64_t queued_count;
    uint64_t started_count;
    uint64_t completed_count;
} PlatFieldEventState;

/* Observa o ciclo original de tarefas e scripts; nunca modifica a RAM do jogo. */
void plat_field_events_init(uint32_t field_loop_entry,
                            uint32_t script_set_entry,
                            uint32_t script_start_entry,
                            uint32_t script_change_entry,
                            uint32_t script_task_entry,
                            uint32_t field_input_process_entry,
                            uint32_t run_init_script_entry);
void plat_field_events_observe_context(uint32_t pc, uint32_t r0,
                                       uint32_t r1, uint32_t lr,
                                       unsigned long frame);
void plat_field_events_observe(uint32_t pc, uint32_t r0, uint32_t r1,
                               uint32_t r2, unsigned long frame);
void plat_field_events_get_state(PlatFieldEventState *out);

#endif
