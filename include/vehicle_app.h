/* The three automotive nodes on the bus.
 *
 * ENGINE publishes ENGINE_STATUS: engine speed, coolant temperature and
 * throttle position, the signals an engine ECU puts on the bus.
 * BODY publishes BODY_STATUS: the four doors, the lights and the seatbelt.
 * DASHBOARD receives both, runs the warning lamp, and raises a fault when a
 * signal it needs stops arriving. */
#ifndef VEHICLE_APP_H
#define VEHICLE_APP_H

#include "can_node.h"
#include "dbc_codecs.h"

#define ENGINE_PERIOD_US 20000u     /* 20 ms */
#define BODY_PERIOD_US 100000u      /* 100 ms */
#define DASHBOARD_PERIOD_US 50000u  /* 50 ms */
#define SIGNAL_STALE_US 100000u     /* a signal missing for 100 ms is stale */

typedef struct {
    can_node_t node;
    engine_status_t status;
    uint64_t next_tx_us;
    int online;
} engine_node_t;

typedef struct {
    can_node_t node;
    body_status_t status;
    uint64_t next_tx_us;
    int online;
} body_node_t;

typedef enum {
    DASH_OK = 0,
    DASH_FAULT_ENGINE_STALE = 1,
    DASH_FAULT_COOLANT_HOT = 2,
    DASH_FAULT_DOOR_AJAR = 3,
    DASH_FAULT_SEATBELT = 4
} dashboard_fault_t;

typedef struct {
    can_node_t node;
    engine_status_t engine;
    body_status_t body;
    uint64_t engine_last_us;
    uint64_t body_last_us;
    int engine_seen;
    int body_seen;
    dashboard_fault_t fault;
    uint32_t warning_lamp;
    uint32_t stale_events;
    uint32_t fault_clears;
    uint32_t frames_decoded;
    uint64_t next_tx_us;
} dashboard_node_t;

void engine_node_init(engine_node_t *node, can_bus_t *bus);
void engine_node_tick(engine_node_t *node, uint64_t now_us);

void body_node_init(body_node_t *node, can_bus_t *bus);
void body_node_tick(body_node_t *node, uint64_t now_us);

void dashboard_node_init(dashboard_node_t *node, can_bus_t *bus);
void dashboard_node_tick(dashboard_node_t *node, uint64_t now_us);

#endif /* VEHICLE_APP_H */
