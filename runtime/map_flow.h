#ifndef PLAT_MAP_FLOW_H
#define PLAT_MAP_FLOW_H

#include <stdint.h>

typedef enum {
    PLAT_MAP_FLOW_IDLE = 0,
    PLAT_MAP_FLOW_STOPPING,
    PLAT_MAP_FLOW_STARTING
} PlatMapFlowPhase;

typedef enum {
    PLAT_MAP_FLOW_UNKNOWN = 0,
    PLAT_MAP_FLOW_CHANGED_MAP,
    PLAT_MAP_FLOW_REPOSITIONED,
    PLAT_MAP_FLOW_RESTARTED_MAP
} PlatMapFlowKind;

typedef struct {
    int32_t map_header_id;
    int32_t warp_id;
    int32_t x;
    int32_t z;
    int32_t face_direction;
} PlatMapLocation;

typedef struct {
    PlatMapFlowPhase phase;
    PlatMapFlowKind last_kind;
    PlatMapLocation from;
    PlatMapLocation to;
    uint32_t map_load_type;
    int temporary_map_change;
    int destination_requested;
    uint32_t field_system;
    uint32_t task;
    unsigned long started_frame;
    unsigned long last_duration_frames;
    uint64_t destination_request_count;
    uint64_t finish_map_count;
    uint64_t start_map_count;
    uint64_t completed_count;
    uint64_t interrupted_count;
} PlatMapFlowState;

/*
 * Observa o ciclo original FieldTransition_FinishMap/StartMap e a solicitação
 * FieldTask_ChangeMapByLocation. O observer só lê a RAM do jogo.
 */
void plat_map_flow_init(uint32_t field_loop_entry,
                        uint32_t finish_map_entry,
                        uint32_t start_map_entry,
                        uint32_t change_location_entry);
void plat_map_flow_observe(uint32_t pc, uint32_t r0, uint32_t r1,
                           unsigned long frame);
void plat_map_flow_get_state(PlatMapFlowState *out);
int plat_map_flow_is_transitioning(void);

#endif
