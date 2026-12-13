/* One node on the modelled bus: bxCAN-style acceptance filter banks, the
 * ISO 11898-1 transmit and receive error counters, error-passive and bus-off
 * states, and recovery after 128 runs of 11 recessive bits. */
#ifndef CAN_NODE_H
#define CAN_NODE_H

#include "can.h"
#include "can_bus.h"

#define CAN_FILTER_BANKS 4u
#define CAN_TEC_ERROR_PASSIVE 128u
#define CAN_TEC_BUS_OFF 256u
#define CAN_REC_ERROR_PASSIVE 128u
#define CAN_RECOVERY_RUNS 128u
#define CAN_RECOVERY_RUN_US (11u * CAN_BIT_TIME_US)
#define CAN_RX_FIFO_DEPTH 3u

typedef enum {
    CAN_STATE_ERROR_ACTIVE = 0,
    CAN_STATE_ERROR_PASSIVE = 1,
    CAN_STATE_BUS_OFF = 2
} can_state_t;

typedef struct {
    uint32_t id;
    uint32_t mask;
} can_filter_t;

struct can_node {
    const char *name;
    can_bus_t *bus;

    can_filter_t filters[CAN_FILTER_BANKS];
    size_t filter_count;
    int list_mode; /* 1 = identifier list, 0 = identifier plus mask */

    uint16_t tec;
    uint16_t rec;
    can_state_t state;
    uint16_t recovery_runs;
    uint64_t idle_us;
    uint32_t bus_off_entries;
    uint32_t bus_off_recoveries;

    can_frame_t tx;
    int tx_pending;
    can_frame_t rx_fifo[CAN_RX_FIFO_DEPTH];
    uint8_t rx_head;
    uint8_t rx_tail;
    uint8_t rx_count;
    uint32_t rx_overflow;

    uint32_t tx_frames;
    uint32_t rx_frames;
    uint32_t tx_errors;
    uint32_t rx_errors;
    uint32_t arbitration_losses;
};

void can_node_init(can_node_t *node, const char *name, can_bus_t *bus);

/* One mask filter bank: accepts when (id & mask) == (filter & mask). */
void can_node_filter_mask(can_node_t *node, uint32_t id, uint32_t mask);

/* Identifier list mode: accepts only the identifiers added here. */
void can_node_filter_list(can_node_t *node, uint32_t id);

int can_node_accepts(const can_node_t *node, uint32_t id);

/* Queue a frame in the transmit mailbox. Refused while the node is bus-off. */
int can_node_send(can_node_t *node, const can_frame_t *frame);

/* Push one frame into the receive FIFO (three deep, like the bxCAN FIFO).
 * Returns 0 when accepted, -1 when the FIFO is full. */
int can_node_push(can_node_t *node, const can_frame_t *frame);

/* Pop one received frame. Returns 1 when a frame was read, 0 when empty. */
int can_node_read(can_node_t *node, can_frame_t *out);

/* Bus errors seen by this node: a transmit error adds 8 to TEC, a receive
 * error adds 1 to REC. */
void can_node_tx_error(can_node_t *node);
void can_node_rx_error(can_node_t *node);

/* Recompute error-active / error-passive / bus-off from the counters. */
void can_node_update_state(can_node_t *node);

/* Idle bus time offered to a bus-off node; 128 runs of 11 recessive bits
 * bring it back to error-active with both counters cleared. */
void can_node_idle(can_node_t *node, uint64_t idle_us);

#endif /* CAN_NODE_H */
