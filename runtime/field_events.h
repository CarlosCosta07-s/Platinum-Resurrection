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

typedef enum {
    PLAT_FIELD_KIND_UNKNOWN = 0,
    PLAT_FIELD_KIND_MAP_OBJECT,
    PLAT_FIELD_KIND_SIGN,
    PLAT_FIELD_KIND_COORDINATE_EVENT,
    PLAT_FIELD_KIND_BACKGROUND_EVENT,
    PLAT_FIELD_KIND_HONEY_TREE,
    PLAT_FIELD_KIND_TILE_BEHAVIOR,
    PLAT_FIELD_KIND_VILLA_FURNITURE,
    PLAT_FIELD_KIND_STEP_UPDATE,
    PLAT_FIELD_KIND_FRAME_TABLE,
    PLAT_FIELD_KIND_PLAYER_OTHER,
    PLAT_FIELD_KIND_AUTOMATIC
} PlatFieldEventKind;

typedef struct {
    uint32_t field_check_sign;
    uint32_t field_check_coord_event;
    uint32_t field_process_step;
    uint32_t villa_furniture_script;
    uint32_t bg_event_script;
    uint32_t honey_tree_interact;
    uint32_t tile_behavior_to_script;
} PlatFieldEventDetailSymbols;

typedef struct {
    int active;
    uint16_t script_id;
    uint8_t script_state;
    uint8_t active_contexts;
    int object_bound;
    PlatFieldScriptOperation operation;
    PlatFieldEventTrigger trigger;
    PlatFieldEventKind kind;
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
void plat_field_events_set_detail_symbols(const PlatFieldEventDetailSymbols *symbols);
void plat_field_events_observe_context(uint32_t pc, uint32_t r0,
                                       uint32_t r1, uint32_t lr,
                                       unsigned long frame);
void plat_field_events_observe(uint32_t pc, uint32_t r0, uint32_t r1,
                               uint32_t r2, unsigned long frame);
void plat_field_events_get_state(PlatFieldEventState *out);

#endif
