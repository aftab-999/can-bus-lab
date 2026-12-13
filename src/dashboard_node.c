#include <string.h>

#include "vehicle_app.h"

void dashboard_node_init(dashboard_node_t *node, can_bus_t *bus)
{
    can_node_init(&node->node, "DASHBOARD", bus);
    /* Identifier list mode: exactly the two frames the cluster needs. */
    can_node_filter_list(&node->node, DBC_ENGINE_STATUS_ID);
    can_node_filter_list(&node->node, DBC_BODY_STATUS_ID);

    memset(&node->engine, 0, sizeof(node->engine));
    memset(&node->body, 0, sizeof(node->body));
    node->engine_last_us = 0u;
    node->body_last_us = 0u;
    node->engine_seen = 0;
    node->body_seen = 0;
    node->fault = DASH_OK;
    node->warning_lamp = 0u;
    node->stale_events = 0u;
    node->fault_clears = 0u;
    node->frames_decoded = 0u;
    node->next_tx_us = 0u;
}

static int doors_open(const body_status_t *body)
{
    return (body->door_fl >= 0.5f) || (body->door_fr >= 0.5f) ||
           (body->door_rl >= 0.5f) || (body->door_rr >= 0.5f);
}

void dashboard_node_tick(dashboard_node_t *node, uint64_t now_us)
{
    can_frame_t frame;

    while (can_node_read(&node->node, &frame)) {
        if (frame.id == DBC_ENGINE_STATUS_ID &&
            dbc_engine_status_unpack(&node->engine, frame.data, frame.dlc) == 0) {
            node->engine_last_us = now_us;
            node->engine_seen = 1;
            node->frames_decoded++;
        } else if (frame.id == DBC_BODY_STATUS_ID &&
                   dbc_body_status_unpack(&node->body, frame.data, frame.dlc) == 0) {
            node->body_last_us = now_us;
            node->body_seen = 1;
            node->frames_decoded++;
        }
    }

    dashboard_fault_t fault = DASH_OK;

    if (!node->engine_seen ||
        (now_us - node->engine_last_us) > SIGNAL_STALE_US) {
        fault = DASH_FAULT_ENGINE_STALE;
    } else if (node->engine.coolant_temp > 110.0f) {
        fault = DASH_FAULT_COOLANT_HOT;
    } else if (doors_open(&node->body) && node->engine.engine_speed > 5.0f) {
        fault = DASH_FAULT_DOOR_AJAR;
    } else if (node->body.seatbelt_buckled < 0.5f &&
               node->engine.engine_speed > 5.0f) {
        fault = DASH_FAULT_SEATBELT;
    }

    if (fault != node->fault) {
        if (fault == DASH_FAULT_ENGINE_STALE) {
            node->stale_events++;
        }
        if (fault == DASH_OK) {
            node->fault_clears++;
        }
        node->fault = fault;
    }
    node->warning_lamp = (fault == DASH_OK) ? 0u : 1u;

    if (now_us >= node->next_tx_us) {
        node->next_tx_us = now_us + DASHBOARD_PERIOD_US;

        dashboard_status_t status;
        status.warning_lamp = (float)node->warning_lamp;
        status.fault_code = (float)fault;

        uint8_t data[CAN_MAX_DLC];
        uint8_t dlc = dbc_dashboard_status_pack(data, &status);

        can_frame_t out;
        memset(&out, 0, sizeof(out));
        out.id = DBC_DASHBOARD_STATUS_ID;
        out.dlc = dlc;
        memcpy(out.data, data, dlc);
        (void)can_node_send(&node->node, &out);
    }
}
