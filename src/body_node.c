#include <string.h>

#include "vehicle_app.h"

void body_node_init(body_node_t *node, can_bus_t *bus)
{
    can_node_init(&node->node, "BODY", bus);
    can_node_filter_list(&node->node, DBC_DASHBOARD_STATUS_ID);
    memset(&node->status, 0, sizeof(node->status));
    node->status.seatbelt_buckled = 1.0f;
    node->next_tx_us = 0u;
    node->online = 1;
}

void body_node_tick(body_node_t *node, uint64_t now_us)
{
    if (!node->online || now_us < node->next_tx_us) {
        return;
    }
    node->next_tx_us = now_us + BODY_PERIOD_US;

    uint8_t data[CAN_MAX_DLC];
    uint8_t dlc = dbc_body_status_pack(data, &node->status);

    can_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.id = DBC_BODY_STATUS_ID;
    frame.dlc = dlc;
    memcpy(frame.data, data, dlc);
    (void)can_node_send(&node->node, &frame);
}
