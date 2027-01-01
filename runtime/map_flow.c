#include "map_flow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt.h"

/* Offsets conferidos em include/field/field_system.h e include/field_task.h. */
#define RAM_START                         0x02000000u
#define RAM_END                           0x02400000u
#define FIELD_SYSTEM_PROCESS_MANAGER      0x00u
#define FIELD_SYSTEM_TASK                 0x10u
#define FIELD_SYSTEM_LOCATION             0x1Cu
#define FIELD_SYSTEM_RUNNING_MAP          0x68u
#define FIELD_SYSTEM_MAP_LOAD_TYPE        0x70u
#define FIELD_SYSTEM_TEMPORARY_MAP_CHANGE 0xB8u
#define FIELD_TASK_FIELD_SYSTEM           0x18u
#define PROCESS_MANAGER_PARENT            0x00u
#define LOCATION_SIZE                     0x14u
#define FIELD_SYSTEM_REQUIRED_SIZE        0xBCu
#define FIELD_TASK_REQUIRED_SIZE          0x1Cu
#define PROCESS_MANAGER_REQUIRED_SIZE     0x04u
#define PENDING_LOCATION_MAX_AGE          1200ul

typedef struct {
    uint32_t field_loop_entry;
    uint32_t finish_map_entry;
    uint32_t start_map_entry;
    uint32_t change_location_entry;
    uint32_t pending_field_system;
    PlatMapLocation pending_location;
    unsigned long pending_frame;
    int pending_valid;
    int trace_enabled;
    PlatMapFlowState state;
} MapFlowTracker;

static MapFlowTracker tracker;

static int in_ram(uint32_t address, uint32_t size)
{
    return size <= RAM_END - RAM_START &&
           address >= RAM_START && address <= RAM_END - size;
}

static int read_location(uint32_t field_system, PlatMapLocation *out)
{
    uint32_t location;

    if (!out || !in_ram(field_system, FIELD_SYSTEM_REQUIRED_SIZE)) return 0;
    location = mem_r32(field_system + FIELD_SYSTEM_LOCATION);
    if (!in_ram(location, LOCATION_SIZE)) return 0;

    out->map_header_id = (int32_t)mem_r32(location);
    out->warp_id = (int32_t)mem_r32(location + 4u);
    out->x = (int32_t)mem_r32(location + 8u);
    out->z = (int32_t)mem_r32(location + 12u);
    out->face_direction = (int32_t)mem_r32(location + 16u);
    return 1;
}

static int same_location(const PlatMapLocation *a, const PlatMapLocation *b)
{
    return a->map_header_id == b->map_header_id &&
           a->warp_id == b->warp_id &&
           a->x == b->x && a->z == b->z &&
           a->face_direction == b->face_direction;
}

static int task_field_system(uint32_t task, uint32_t *field_system)
{
    uint32_t owner;

    if (!field_system || !in_ram(task, FIELD_TASK_REQUIRED_SIZE)) return 0;
    owner = mem_r32(task + FIELD_TASK_FIELD_SYSTEM);
    if (!in_ram(owner, FIELD_SYSTEM_REQUIRED_SIZE)) return 0;

    *field_system = owner;
    return 1;
}

static int pending_is_fresh(uint32_t field_system, unsigned long frame)
{
    return tracker.pending_valid &&
           tracker.pending_field_system == field_system &&
           frame >= tracker.pending_frame &&
           frame - tracker.pending_frame <= PENDING_LOCATION_MAX_AGE;
}

static void trace_begin(unsigned long frame, const char *reason)
{
    if (!tracker.trace_enabled) return;

    printf("[map-flow] frame=%lu begin=%s map=%d load-type=%u temporary=%d task=%08X\n",
           frame, reason, tracker.state.from.map_header_id,
           tracker.state.map_load_type, tracker.state.temporary_map_change,
           tracker.state.task);
}

static void trace_request(unsigned long frame)
{
    if (!tracker.trace_enabled) return;

    printf("[map-flow] frame=%lu destination-request map=%d warp=%d x=%d z=%d dir=%d\n",
           frame, tracker.pending_location.map_header_id,
           tracker.pending_location.warp_id, tracker.pending_location.x,
           tracker.pending_location.z, tracker.pending_location.face_direction);
}

static const char *flow_kind_name(PlatMapFlowKind kind)
{
    switch (kind) {
    case PLAT_MAP_FLOW_CHANGED_MAP: return "map-change";
    case PLAT_MAP_FLOW_REPOSITIONED: return "same-map-warp";
    case PLAT_MAP_FLOW_RESTARTED_MAP: return "same-map-resume";
    default: return "unknown";
    }
}

static void trace_complete(unsigned long frame)
{
    if (!tracker.trace_enabled) return;

    printf("[map-flow] frame=%lu complete kind=%s from=%d to=%d warp=%d x=%d z=%d duration=%lu\\n",
           frame, flow_kind_name(tracker.state.last_kind),
           tracker.state.from.map_header_id, tracker.state.to.map_header_id,
           tracker.state.to.warp_id, tracker.state.to.x, tracker.state.to.z,
           tracker.state.last_duration_frames);
}

static void begin_flow(uint32_t field_system, uint32_t task,
                       unsigned long frame, const char *reason)
{
    PlatMapLocation current;

    if (!read_location(field_system, &current)) return;

    if (tracker.state.phase != PLAT_MAP_FLOW_IDLE) {
        tracker.state.interrupted_count++;
    }

    tracker.state.phase = PLAT_MAP_FLOW_STOPPING;
    tracker.state.from = current;
    tracker.state.to = current;
    tracker.state.map_load_type = mem_r32(field_system + FIELD_SYSTEM_MAP_LOAD_TYPE);
    tracker.state.temporary_map_change =
        mem_r32(field_system + FIELD_SYSTEM_TEMPORARY_MAP_CHANGE) != 0u;
    tracker.state.destination_requested = 0;
    tracker.state.field_system = field_system;
    tracker.state.task = task;
    tracker.state.started_frame = frame;

    if (pending_is_fresh(field_system, frame)) {
        tracker.state.to = tracker.pending_location;
        tracker.state.destination_requested = 1;
    }

    trace_begin(frame, reason);
}

static void observe_change_location(uint32_t task, uint32_t next_location,
                                    unsigned long frame)
{
    uint32_t field_system;
    PlatMapLocation destination;

    if (!task_field_system(task, &field_system) ||
        !in_ram(next_location, LOCATION_SIZE))
        return;

    destination.map_header_id = (int32_t)mem_r32(next_location);
    destination.warp_id = (int32_t)mem_r32(next_location + 4u);
    destination.x = (int32_t)mem_r32(next_location + 8u);
    destination.z = (int32_t)mem_r32(next_location + 12u);
    destination.face_direction = (int32_t)mem_r32(next_location + 16u);

    /*
     * FieldTask_ChangeMapByLocation também é usado para reposicionar objetos
     * sem descarregar o mapa. Só o tratamos como destino de transição quando
     * FinishMap já colocou este FieldSystem no estado STOPPING.
     */
    if (tracker.state.phase != PLAT_MAP_FLOW_STOPPING ||
        tracker.state.field_system != field_system)
        return;

    tracker.pending_field_system = field_system;
    tracker.pending_location = destination;
    tracker.pending_frame = frame;
    tracker.pending_valid = 1;
    tracker.state.destination_request_count++;
    tracker.state.to = destination;
    tracker.state.destination_requested = 1;

    trace_request(frame);
}

static void observe_finish_map(uint32_t task, unsigned long frame)
{
    uint32_t field_system;

    if (!task_field_system(task, &field_system)) return;

    tracker.state.finish_map_count++;
    if (tracker.state.phase == PLAT_MAP_FLOW_IDLE) {
        begin_flow(field_system, task, frame, "finish-map");
    } else if (tracker.state.field_system != field_system) {
        begin_flow(field_system, task, frame, "finish-map-replaced");
    }

    tracker.state.phase = PLAT_MAP_FLOW_STOPPING;
    tracker.state.field_system = field_system;
    tracker.state.task = task;
}

static void observe_start_map(uint32_t task, unsigned long frame)
{
    uint32_t field_system;

    if (!task_field_system(task, &field_system)) return;

    tracker.state.start_map_count++;
    if (tracker.state.phase == PLAT_MAP_FLOW_IDLE ||
        tracker.state.field_system != field_system) {
        begin_flow(field_system, task, frame, "start-map");
    }

    if (pending_is_fresh(field_system, frame)) {
        tracker.state.to = tracker.pending_location;
        tracker.state.destination_requested = 1;
    }

    tracker.state.phase = PLAT_MAP_FLOW_STARTING;
    tracker.state.field_system = field_system;
    tracker.state.task = task;
}

static void complete_if_map_is_running(uint32_t field_system, unsigned long frame)
{
    uint32_t process_manager, parent;
    PlatMapLocation current;

    if (tracker.state.phase != PLAT_MAP_FLOW_STARTING ||
        tracker.state.field_system != field_system ||
        !read_location(field_system, &current))
        return;

    process_manager = mem_r32(field_system + FIELD_SYSTEM_PROCESS_MANAGER);
    if (!in_ram(process_manager, PROCESS_MANAGER_REQUIRED_SIZE)) return;
    parent = mem_r32(process_manager + PROCESS_MANAGER_PARENT);

    /* O mapa só está pronto após o pai existir e runningFieldMap ser TRUE. */
    if (!in_ram(parent, 4u) ||
        mem_r32(field_system + FIELD_SYSTEM_RUNNING_MAP) == 0u)
        return;

    tracker.state.to = current;
    if (tracker.state.from.map_header_id != current.map_header_id) {
        tracker.state.last_kind = PLAT_MAP_FLOW_CHANGED_MAP;
    } else if (!same_location(&tracker.state.from, &current)) {
        tracker.state.last_kind = PLAT_MAP_FLOW_REPOSITIONED;
    } else {
        tracker.state.last_kind = PLAT_MAP_FLOW_RESTARTED_MAP;
    }
    tracker.state.last_duration_frames =
        frame >= tracker.state.started_frame ? frame - tracker.state.started_frame : 0ul;
    tracker.state.completed_count++;
    tracker.state.phase = PLAT_MAP_FLOW_IDLE;
    tracker.state.task = 0;
    tracker.state.destination_requested = 0;
    tracker.pending_valid = 0;
    trace_complete(frame);
}

static void observe_field_loop(uint32_t field_system, unsigned long frame)
{
    if (!in_ram(field_system, FIELD_SYSTEM_REQUIRED_SIZE)) return;

    if (tracker.state.phase == PLAT_MAP_FLOW_IDLE) {
        /* Remove pedidos velhos que nunca chegaram a virar uma transição. */
        if (tracker.pending_valid &&
            (frame < tracker.pending_frame ||
             frame - tracker.pending_frame > PENDING_LOCATION_MAX_AGE))
            tracker.pending_valid = 0;
        return;
    }

    if (tracker.state.field_system != field_system) return;
    complete_if_map_is_running(field_system, frame);
}

void plat_map_flow_init(uint32_t field_loop_entry,
                        uint32_t finish_map_entry,
                        uint32_t start_map_entry,
                        uint32_t change_location_entry)
{
    const char *trace = getenv("PLAT_MAP_TRACE");

    memset(&tracker, 0, sizeof tracker);
    tracker.field_loop_entry = field_loop_entry;
    tracker.finish_map_entry = finish_map_entry;
    tracker.start_map_entry = start_map_entry;
    tracker.change_location_entry = change_location_entry;
    tracker.trace_enabled = trace && trace[0] && strcmp(trace, "0") != 0;
}

void plat_map_flow_observe(uint32_t pc, uint32_t r0, uint32_t r1,
                           unsigned long frame)
{
    if (!pc) return;

    if (tracker.change_location_entry && pc == tracker.change_location_entry) {
        observe_change_location(r0, r1, frame);
        return;
    }

    if (tracker.finish_map_entry && pc == tracker.finish_map_entry) {
        observe_finish_map(r0, frame);
        return;
    }

    if (tracker.start_map_entry && pc == tracker.start_map_entry) {
        observe_start_map(r0, frame);
        return;
    }

    if (tracker.field_loop_entry && pc == tracker.field_loop_entry) {
        observe_field_loop(r0, frame);
    }
}

void plat_map_flow_get_state(PlatMapFlowState *out)
{
    if (!out) return;
    *out = tracker.state;
}

int plat_map_flow_is_transitioning(void)
{
    return tracker.state.phase != PLAT_MAP_FLOW_IDLE;
}
