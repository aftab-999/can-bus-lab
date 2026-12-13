/* A scripted run of the vehicle network, printed as a table so the behaviour
 * can be read without a debugger. Nothing here talks to hardware. */
#include <stdio.h>
#include <string.h>

#include "vehicle_app.h"

typedef struct {
    can_bus_t bus;
    engine_node_t engine;
    body_node_t body;
    dashboard_node_t dash;
} vehicle_t;

static const char *fault_name(dashboard_fault_t fault)
{
    switch (fault) {
    case DASH_OK: return "none";
    case DASH_FAULT_ENGINE_STALE: return "engine signal stale";
    case DASH_FAULT_COOLANT_HOT: return "coolant hot";
    case DASH_FAULT_DOOR_AJAR: return "door open while moving";
    case DASH_FAULT_SEATBELT: return "seatbelt unbuckled while moving";
    default: return "?";
    }
}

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

static void print_row(const vehicle_t *v, const char *what)
{
    printf("%6.0f ms  %5.0f rpm  %4.0f degC  lamp %u  fault: %-32s  %s\n",
           (double)v->bus.now_us / 1000.0,
           (double)v->dash.engine.engine_speed,
           (double)v->dash.engine.coolant_temp,
           v->dash.warning_lamp,
           fault_name(v->dash.fault),
           what);
}

int main(void)
{
    vehicle_t v;
    can_bus_init(&v.bus);
    engine_node_init(&v.engine, &v.bus);
    body_node_init(&v.body, &v.bus);
    dashboard_node_init(&v.dash, &v.bus);

    v.engine.status.engine_speed = 2000.0f;
    v.engine.status.coolant_temp = 85.0f;
    v.engine.status.throttle_pos = 18.0f;
    v.body.status.seatbelt_buckled = 1.0f;

    printf("can-bus-lab: automotive CAN network, host simulation\n");
    printf("500 kbit/s, 3 nodes, DBC-driven codecs\n\n");
    printf("   time    speed      temp\n");

    vehicle_run(&v, 100);
    print_row(&v, "engine and body online");

    v.engine.status.coolant_temp = 118.0f;
    vehicle_run(&v, 100);
    print_row(&v, "coolant over 110 degC");

    v.engine.status.coolant_temp = 85.0f;
    v.body.status.seatbelt_buckled = 0.0f;
    vehicle_run(&v, 100);
    print_row(&v, "seatbelt unbuckled at speed");

    v.body.status.seatbelt_buckled = 1.0f;
    vehicle_run(&v, 100);
    print_row(&v, "belt buckled again");

    v.engine.online = 0;
    vehicle_run(&v, 200);
    print_row(&v, "engine node silent for 200 ms");

    v.engine.online = 1;
    vehicle_run(&v, 100);
    print_row(&v, "engine node back");

    for (int i = 0; i < 32; i++) {
        can_node_tx_error(&v.engine.node);
    }
    printf("\nengine node driven to bus-off: state %d, TEC %u, recoveries so far %u\n",
           (int)v.engine.node.state, (unsigned)v.engine.node.tec,
           (unsigned)v.engine.node.bus_off_recoveries);
    vehicle_run(&v, 30);
    print_row(&v, "engine back after idle-bus recovery");
    printf("after recovery: state %d, TEC %u, bus-off recoveries %u\n",
           (int)v.engine.node.state, (unsigned)v.engine.node.tec,
           (unsigned)v.engine.node.bus_off_recoveries);

    printf("\nframes on the bus: %u, arbitration losses: %u\n",
           (unsigned)v.bus.frames_transmitted, (unsigned)v.bus.arbitration_losses);
    printf("dashboard decoded %u frames, stale events %u, fault clears %u\n",
           (unsigned)v.dash.frames_decoded, (unsigned)v.dash.stale_events,
           (unsigned)v.dash.fault_clears);
    return 0;
}
