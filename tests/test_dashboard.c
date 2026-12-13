#include <string.h>

#include "test.h"
#include "vehicle_app.h"

typedef struct {
    can_bus_t bus;
    engine_node_t engine;
    body_node_t body;
    dashboard_node_t dash;
} vehicle_t;

static void vehicle_init(vehicle_t *v)
{
    can_bus_init(&v->bus);
    engine_node_init(&v->engine, &v->bus);
    body_node_init(&v->body, &v->bus);
    dashboard_node_init(&v->dash, &v->bus);

    v->engine.status.engine_speed = 2000.0f;
    v->engine.status.coolant_temp = 85.0f;
    v->engine.status.throttle_pos = 20.0f;
    v->body.status.seatbelt_buckled = 1.0f;
}

/* One millisecond of vehicle time: every node gets its tick, then the bus
 * carries whatever they queued. */
static void vehicle_run(vehicle_t *v, uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i++) {
        uint64_t now = v->bus.now_us;
        engine_node_tick(&v->engine, now);
        body_node_tick(&v->body, now);
        dashboard_node_tick(&v->dash, now);
        can_bus_run_until(&v->bus, now + 1000u);
    }
}

void test_dashboard(void)
{
    vehicle_t v;
    vehicle_init(&v);

    /* Normal driving: the cluster decodes both frames and the lamp is off. */
    vehicle_run(&v, 200);
    CHECK_INT(v.dash.engine_seen, 1);
    CHECK_INT(v.dash.body_seen, 1);
    CHECK_NEAR(v.dash.engine.engine_speed, 2000.0f, 0.001);
    CHECK_NEAR(v.dash.engine.coolant_temp, 85.0f, 0.001);
    CHECK_NEAR(v.dash.engine.throttle_pos, 20.0f, 0.001);
    CHECK_NEAR(v.dash.body.seatbelt_buckled, 1.0f, 0.001);
    CHECK_INT(v.dash.fault, DASH_OK);
    CHECK_INT(v.dash.warning_lamp, 0);
    CHECK_INT(v.dash.frames_decoded > 10, 1);
    CHECK_INT(v.bus.frames_transmitted > 10, 1);

    /* The counters start clean from here; the first tick before any frame
     * arrived counted as a cold-start stale event, which is correct for a
     * cluster that has not seen a frame yet. */
    v.dash.stale_events = 0u;
    v.dash.fault_clears = 0u;

    /* The engine node goes silent. The dashboard holds the last value, then
     * raises a stale-signal fault once 100 ms pass without a frame. */
    v.engine.online = 0;
    vehicle_run(&v, 60);
    CHECK_INT(v.dash.warning_lamp, 0);
    vehicle_run(&v, 100);
    CHECK_INT(v.dash.warning_lamp, 1);
    CHECK_INT(v.dash.fault, DASH_FAULT_ENGINE_STALE);
    CHECK_INT(v.dash.stale_events, 1);

    /* The engine node comes back and the fault clears. */
    v.engine.online = 1;
    vehicle_run(&v, 100);
    CHECK_INT(v.dash.warning_lamp, 0);
    CHECK_INT(v.dash.fault, DASH_OK);
    CHECK_INT(v.dash.fault_clears, 1);

    /* Coolant over 110 degC lights the lamp with its own fault code. */
    v.engine.status.coolant_temp = 120.0f;
    vehicle_run(&v, 100);
    CHECK_INT(v.dash.warning_lamp, 1);
    CHECK_INT(v.dash.fault, DASH_FAULT_COOLANT_HOT);
    v.engine.status.coolant_temp = 85.0f;
    vehicle_run(&v, 100);
    CHECK_INT(v.dash.warning_lamp, 0);

    /* A door open while the car is moving. */
    v.body.status.door_fl = 1.0f;
    vehicle_run(&v, 150);
    CHECK_INT(v.dash.warning_lamp, 1);
    CHECK_INT(v.dash.fault, DASH_FAULT_DOOR_AJAR);
    v.body.status.door_fl = 0.0f;
    vehicle_run(&v, 150);
    CHECK_INT(v.dash.warning_lamp, 0);

    /* A door open while stationary is not a fault. */
    v.engine.status.engine_speed = 0.0f;
    v.body.status.door_fl = 1.0f;
    vehicle_run(&v, 150);
    CHECK_INT(v.dash.warning_lamp, 0);
    v.body.status.door_fl = 0.0f;

    /* Seatbelt off while moving. */
    v.engine.status.engine_speed = 2000.0f;
    v.body.status.seatbelt_buckled = 0.0f;
    vehicle_run(&v, 150);
    CHECK_INT(v.dash.warning_lamp, 1);
    CHECK_INT(v.dash.fault, DASH_FAULT_SEATBELT);
    v.body.status.seatbelt_buckled = 1.0f;
    vehicle_run(&v, 150);
    CHECK_INT(v.dash.warning_lamp, 0);
    CHECK_INT(v.dash.fault, DASH_OK);

    /* The dashboard publishes its own status frame and the engine node
     * receives it. */
    CHECK_INT(v.engine.node.rx_frames > 0, 1);
    can_frame_t frame;
    int read_any = 0;
    dashboard_status_t published;
    memset(&published, 0, sizeof(published));
    while (can_node_read(&v.engine.node, &frame)) {
        if (frame.id == DBC_DASHBOARD_STATUS_ID) {
            CHECK_INT(dbc_dashboard_status_unpack(&published, frame.data, frame.dlc), 0);
            read_any = 1;
        }
    }
    CHECK_INT(read_any, 1);

    /* A bus fault: the engine node's transmit errors push TEC to bus-off, so
     * it stops transmitting until the bus has been idle long enough. */
    vehicle_init(&v);
    vehicle_run(&v, 200);
    CHECK_INT(v.dash.warning_lamp, 0);

    for (int i = 0; i < 32; i++) {
        can_node_tx_error(&v.engine.node);
    }
    CHECK_INT(v.engine.node.state, CAN_STATE_BUS_OFF);
    CHECK_INT(v.engine.node.tec, 256);
    CHECK_INT(can_node_send(&v.engine.node, &(can_frame_t){ 0x100, 8, { 0 } }), -1);

    uint32_t decoded_at_bus_off = v.dash.frames_decoded;
    uint32_t tx_at_bus_off = v.engine.node.tx_frames;
    vehicle_run(&v, 30);
    CHECK_INT(v.engine.node.state, CAN_STATE_ERROR_ACTIVE);
    CHECK_INT(v.engine.node.bus_off_recoveries, 1);
    CHECK_INT(v.engine.node.tec, 0);
    CHECK_INT(v.engine.node.tx_frames > tx_at_bus_off, 1);
    CHECK_INT(v.dash.frames_decoded > decoded_at_bus_off, 1);
    CHECK_INT(v.dash.warning_lamp, 0); /* the outage stayed under 100 ms */

    /* A longer outage: the engine node stops transmitting altogether, the
     * dashboard raises the fault, and it clears when the node returns. */
    v.engine.online = 0;
    vehicle_run(&v, 200);
    CHECK_INT(v.dash.warning_lamp, 1);
    CHECK_INT(v.dash.fault, DASH_FAULT_ENGINE_STALE);
    v.engine.online = 1;
    vehicle_run(&v, 100);
    CHECK_INT(v.dash.warning_lamp, 0);
    CHECK_INT(v.dash.fault, DASH_OK);
}
