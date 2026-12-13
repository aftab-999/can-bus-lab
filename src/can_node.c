#include <string.h>

#include "can_node.h"

void can_node_init(can_node_t *node, const char *name, can_bus_t *bus)
{
    memset(node, 0, sizeof(*node));
    node->name = name;
    node->bus = bus;
    node->state = CAN_STATE_ERROR_ACTIVE;
    if (bus != NULL) {
        can_bus_attach(bus, node);
    }
}

void can_node_filter_mask(can_node_t *node, uint32_t id, uint32_t mask)
{
    node->list_mode = 0;
    node->filter_count = 0;
    if (node->filter_count < CAN_FILTER_BANKS) {
        node->filters[node->filter_count].id = id & CAN_STANDARD_ID_MASK;
        node->filters[node->filter_count].mask = mask & CAN_STANDARD_ID_MASK;
        node->filter_count++;
    }
}

void can_node_filter_list(can_node_t *node, uint32_t id)
{
    node->list_mode = 1;
    if (node->filter_count < CAN_FILTER_BANKS) {
        node->filters[node->filter_count].id = id & CAN_STANDARD_ID_MASK;
        node->filters[node->filter_count].mask = CAN_STANDARD_ID_MASK;
        node->filter_count++;
    }
}

int can_node_accepts(const can_node_t *node, uint32_t id)
{
    if (node->filter_count == 0u) {
        return 0;
    }
    for (size_t i = 0; i < node->filter_count; i++) {
        if (node->list_mode) {
            if (node->filters[i].id == (id & CAN_STANDARD_ID_MASK)) {
                return 1;
            }
        } else if ((id & node->filters[i].mask) ==
                   (node->filters[i].id & node->filters[i].mask)) {
            return 1;
        }
    }
    return 0;
}

int can_node_send(can_node_t *node, const can_frame_t *frame)
{
    if (node->state == CAN_STATE_BUS_OFF) {
        return -1;
    }
    if (frame == NULL || frame->dlc > CAN_MAX_DLC) {
        return -1;
    }
    node->tx = *frame;
    node->tx.id &= CAN_STANDARD_ID_MASK;
    node->tx_pending = 1;
    return 0;
}

int can_node_push(can_node_t *node, const can_frame_t *frame)
{
    if (node->rx_count >= CAN_RX_FIFO_DEPTH) {
        node->rx_overflow++;
        return -1;
    }
    node->rx_fifo[node->rx_head] = *frame;
    node->rx_head = (uint8_t)((node->rx_head + 1u) % CAN_RX_FIFO_DEPTH);
    node->rx_count++;
    return 0;
}

int can_node_read(can_node_t *node, can_frame_t *out)
{
    if (node->rx_count == 0u) {
        return 0;
    }
    *out = node->rx_fifo[node->rx_tail];
    node->rx_tail = (uint8_t)((node->rx_tail + 1u) % CAN_RX_FIFO_DEPTH);
    node->rx_count--;
    return 1;
}

void can_node_update_state(can_node_t *node)
{
    if (node->tec >= CAN_TEC_BUS_OFF) {
        if (node->state != CAN_STATE_BUS_OFF) {
            node->bus_off_entries++;
            node->recovery_runs = 0u;
            node->idle_us = 0u;
        }
        node->state = CAN_STATE_BUS_OFF;
        node->tx_pending = 0;
        return;
    }
    if (node->tec >= CAN_TEC_ERROR_PASSIVE || node->rec >= CAN_REC_ERROR_PASSIVE) {
        node->state = CAN_STATE_ERROR_PASSIVE;
        return;
    }
    node->state = CAN_STATE_ERROR_ACTIVE;
}

void can_node_tx_error(can_node_t *node)
{
    node->tx_errors++;
    node->tec = (node->tec > 248u) ? 256u : (uint16_t)(node->tec + 8u);
    can_node_update_state(node);
}

void can_node_rx_error(can_node_t *node)
{
    node->rx_errors++;
    node->rec = (node->rec > 254u) ? 256u : (uint16_t)(node->rec + 1u);
    can_node_update_state(node);
}

void can_node_idle(can_node_t *node, uint64_t idle_us)
{
    if (node->state != CAN_STATE_BUS_OFF) {
        return;
    }
    node->idle_us += idle_us;
    while (node->idle_us >= CAN_RECOVERY_RUN_US) {
        node->idle_us -= CAN_RECOVERY_RUN_US;
        if (node->recovery_runs < CAN_RECOVERY_RUNS) {
            node->recovery_runs++;
        }
    }
    if (node->recovery_runs >= CAN_RECOVERY_RUNS) {
        node->tec = 0u;
        node->rec = 0u;
        node->recovery_runs = 0u;
        node->idle_us = 0u;
        node->state = CAN_STATE_ERROR_ACTIVE;
        node->bus_off_recoveries++;
    }
}
