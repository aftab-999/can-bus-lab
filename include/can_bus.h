/* A modelled CAN bus: arbitration between contending nodes, frame timing at
 * 500 kbit/s, delivery to nodes whose acceptance filters match, and the idle
 * bus that drives bus-off recovery. No hardware is involved. */
#ifndef CAN_BUS_H
#define CAN_BUS_H

#include <stddef.h>

#include "can.h"

#define CAN_BUS_MAX_NODES 8u

typedef struct can_node can_node_t;

typedef struct {
    can_node_t *nodes[CAN_BUS_MAX_NODES];
    size_t node_count;
    uint64_t now_us;
    uint32_t frames_transmitted;
    uint32_t arbitration_losses;
} can_bus_t;

void can_bus_init(can_bus_t *bus);
int can_bus_attach(can_bus_t *bus, can_node_t *node);

/* Run the bus forward, letting any node with a pending frame contend. Returns
 * the number of frames that went out. Idle time is spent on bus-off recovery. */
uint32_t can_bus_run_until(can_bus_t *bus, uint64_t until_us);

/* One arbitration round: transmit the lowest-identifier pending frame. Returns
 * 1 if a frame went out, 0 if nobody was waiting. */
int can_bus_step(can_bus_t *bus);

/* Advance the clock with the bus idle. */
void can_bus_advance(can_bus_t *bus, uint64_t us);

#endif /* CAN_BUS_H */
