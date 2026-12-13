#include <string.h>

#include "can_bus.h"
#include "can_node.h"

uint32_t can_frame_bits(uint8_t dlc)
{
    if (dlc > CAN_MAX_DLC) {
        dlc = CAN_MAX_DLC;
    }
    return 47u + 8u * (uint32_t)dlc;
}

uint32_t can_frame_time_us(uint8_t dlc)
{
    return can_frame_bits(dlc) * CAN_BIT_TIME_US;
}

void can_bus_init(can_bus_t *bus)
{
    memset(bus, 0, sizeof(*bus));
}

int can_bus_attach(can_bus_t *bus, can_node_t *node)
{
    if (bus == NULL || node == NULL || bus->node_count >= CAN_BUS_MAX_NODES) {
        return -1;
    }
    bus->nodes[bus->node_count] = node;
    bus->node_count++;
    return 0;
}

void can_bus_advance(can_bus_t *bus, uint64_t us)
{
    bus->now_us += us;
    for (size_t i = 0; i < bus->node_count; i++) {
        can_node_idle(bus->nodes[i], us);
    }
}

int can_bus_step(can_bus_t *bus)
{
    /* Arbitration is bit-wise on the identifier: every node that is ready
     * drives its identifier onto the bus, a recessive bit loses to a dominant
     * one, and the lowest identifier wins without any of its bits being
     * corrupted. A node that loses simply keeps its frame queued. */
    can_node_t *winner = NULL;

    for (size_t i = 0; i < bus->node_count; i++) {
        can_node_t *node = bus->nodes[i];
        if (!node->tx_pending || node->state == CAN_STATE_BUS_OFF) {
            continue;
        }
        if (winner == NULL || node->tx.id < winner->tx.id) {
            winner = node;
        }
    }
    if (winner == NULL) {
        return 0;
    }

    for (size_t i = 0; i < bus->node_count; i++) {
        can_node_t *node = bus->nodes[i];
        if (node == winner || !node->tx_pending || node->state == CAN_STATE_BUS_OFF) {
            continue;
        }
        node->arbitration_losses++;
        bus->arbitration_losses++;
    }

    can_frame_t frame = winner->tx;
    winner->tx_pending = 0;
    winner->tx_frames++;
    if (winner->tec > 0u) {
        winner->tec--;
    }
    can_node_update_state(winner);

    for (size_t i = 0; i < bus->node_count; i++) {
        can_node_t *node = bus->nodes[i];
        if (node == winner || node->state == CAN_STATE_BUS_OFF ||
            !can_node_accepts(node, frame.id)) {
            continue;
        }
        (void)can_node_push(node, &frame);
        node->rx_frames++;
        if (node->rec > 0u) {
            node->rec--;
        }
        can_node_update_state(node);
    }

    bus->frames_transmitted++;
    bus->now_us += can_frame_time_us(frame.dlc);
    return 1;
}

uint32_t can_bus_run_until(can_bus_t *bus, uint64_t until_us)
{
    uint32_t sent = 0u;

    while (bus->now_us < until_us) {
        if (can_bus_step(bus)) {
            sent++;
            continue;
        }
        can_bus_advance(bus, until_us - bus->now_us);
    }
    return sent;
}
