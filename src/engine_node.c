#include <string.h>

#include "vehicle_app.h"

void engine_node_init(engine_node_t *node, can_bus_t *bus)
{
    can_node_init(&node->node, "ENGINE", bus);
    /* Only listens for the dashboard's status frame. */
    can_node_filter_list(&node->node, DBC_DASHBOARD_STATUS_ID);
    node->status.engine_speed = 0.0f;
    node->status.coolant_temp = 40.0f;
    node->status.throttle_pos = 0.0f;
    node->next_tx_us = 0u;
    node->online = 1;
}

void engine_node_tick(engine_node_t *node, uint64_t now_us)
{
    if (!node->online || now_us < node->next_tx_us) {
        return;
    }
    node->next_tx_us = now_us + ENGINE_PERIOD_US;

    uint8_t data[CAN_MAX_DLC];
    uint8_t dlc = dbc_engine_status_pack(data, &node->status);

    can_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.id = DBC_ENGINE_STATUS_ID;
    frame.dlc = dlc;
    memcpy(frame.data, data, dlc);
    (void)can_node_send(&node->node, &frame);
}
