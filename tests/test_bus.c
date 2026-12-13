#include <string.h>

#include "can_bus.h"
#include "can_node.h"
#include "test.h"

static can_frame_t frame_with(uint32_t id, uint8_t dlc, uint8_t fill)
{
    can_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.id = id;
    frame.dlc = dlc;
    for (uint8_t i = 0; i < dlc; i++) {
        frame.data[i] = fill;
    }
    return frame;
}

void test_bus(void)
{
    /* Frame timing on the wire at 500 kbit/s. */
    CHECK_INT(can_frame_bits(8), 111);
    CHECK_INT(can_frame_time_us(8), 222);
    CHECK_INT(can_frame_bits(0), 47);
    CHECK_INT(can_frame_time_us(0), 94);

    /* Arbitration: the lower identifier wins and the loser keeps its frame. */
    can_bus_t bus;
    can_node_t engine;
    can_node_t body;
    can_node_t dash;
    can_node_t other;

    can_bus_init(&bus);
    can_node_init(&engine, "ENGINE", &bus);
    can_node_init(&body, "BODY", &bus);
    can_node_init(&dash, "DASHBOARD", &bus);
    can_node_init(&other, "OTHER", &bus);

    can_node_filter_mask(&other, 0x000, 0x000); /* accepts everything */
    can_node_filter_mask(&dash, 0x200, 0x600);  /* accepts 0x200 and 0x300 */

    CHECK_INT(bus.node_count, 4);

    can_frame_t engine_frame = frame_with(0x100, 8, 0xA5);
    can_frame_t body_frame = frame_with(0x200, 2, 0x51);
    CHECK_INT(can_node_send(&engine, &engine_frame), 0);
    CHECK_INT(can_node_send(&body, &body_frame), 0);

    CHECK_INT(can_bus_step(&bus), 1);
    CHECK_INT(bus.frames_transmitted, 1);
    CHECK_INT(engine.arbitration_losses, 0);
    CHECK_INT(body.arbitration_losses, 1);
    CHECK_INT(engine.tx_frames, 1);
    CHECK_INT(body.tx_frames, 0);
    CHECK_INT(bus.now_us, 222); /* one 8-byte frame */

    CHECK_INT(can_bus_step(&bus), 1);
    CHECK_INT(body.tx_frames, 1);
    CHECK_INT(body.arbitration_losses, 1); /* lost once, not twice */

    /* Delivery follows the filters, not the sender's intention. */
    CHECK_INT(other.rx_frames, 2);
    CHECK_INT(dash.rx_frames, 1);
    CHECK_INT(engine.rx_frames, 0);

    can_frame_t received;
    CHECK_INT(can_node_read(&other, &received), 1);
    CHECK_INT(received.id, 0x100);
    CHECK_INT(received.data[0], 0xA5);
    CHECK_INT(can_node_read(&other, &received), 1);
    CHECK_INT(received.id, 0x200);
    CHECK_INT(received.dlc, 2);
    CHECK_INT(can_node_read(&other, &received), 0);

    /* Mask filter banks. */
    can_node_t masked;
    can_node_init(&masked, "MASKED", NULL);
    can_node_filter_mask(&masked, 0x200, 0x600);
    CHECK_INT(can_node_accepts(&masked, 0x200), 1);
    CHECK_INT(can_node_accepts(&masked, 0x300), 1);
    CHECK_INT(can_node_accepts(&masked, 0x100), 0);
    CHECK_INT(can_node_accepts(&masked, 0x400), 0);

    /* Identifier list banks. */
    can_node_t listed;
    can_node_init(&listed, "LISTED", NULL);
    can_node_filter_list(&listed, 0x100);
    can_node_filter_list(&listed, 0x300);
    CHECK_INT(can_node_accepts(&listed, 0x100), 1);
    CHECK_INT(can_node_accepts(&listed, 0x300), 1);
    CHECK_INT(can_node_accepts(&listed, 0x200), 0);
    CHECK_INT(can_node_accepts(&listed, 0x101), 0);

    /* A node with no filter banks receives nothing. */
    can_node_t unfiltered;
    can_node_init(&unfiltered, "UNFILTERED", NULL);
    CHECK_INT(can_node_accepts(&unfiltered, 0x100), 0);

    /* Transmit errors: +8 each, error-passive at 128, bus-off at 256. */
    can_bus_t fault_bus;
    can_node_t faulty;
    can_bus_init(&fault_bus);
    can_node_init(&faulty, "FAULTY", &fault_bus);

    for (int i = 0; i < 15; i++) {
        can_node_tx_error(&faulty);
    }
    CHECK_INT(faulty.tec, 120);
    CHECK_INT(faulty.state, CAN_STATE_ERROR_ACTIVE);
    can_node_tx_error(&faulty);
    CHECK_INT(faulty.tec, 128);
    CHECK_INT(faulty.state, CAN_STATE_ERROR_PASSIVE);
    CHECK_INT(faulty.tx_errors, 16);

    /* Error-passive nodes still transmit. */
    can_frame_t faulty_frame = frame_with(0x300, 1, 0x03);
    CHECK_INT(can_node_send(&faulty, &faulty_frame), 0);
    CHECK_INT(can_bus_step(&fault_bus), 1);
    CHECK_INT(faulty.tx_frames, 1);
    CHECK_INT(faulty.tec, 127);

    for (int i = 0; i < 17; i++) {
        can_node_tx_error(&faulty);
    }
    CHECK_INT(faulty.tec, 256);
    CHECK_INT(faulty.state, CAN_STATE_BUS_OFF);
    CHECK_INT(faulty.bus_off_entries, 1);
    CHECK_INT(faulty.tx_pending, 0);

    /* A bus-off node cannot queue a frame and cannot receive one. */
    CHECK_INT(can_node_send(&faulty, &faulty_frame), -1);

    /* Recovery needs 128 runs of 11 recessive bits on an idle bus. */
    can_bus_advance(&fault_bus, 1000);
    CHECK_INT(faulty.recovery_runs, 45);
    CHECK_INT(faulty.state, CAN_STATE_BUS_OFF);
    can_bus_advance(&fault_bus, 2000);
    CHECK_INT(faulty.state, CAN_STATE_ERROR_ACTIVE);
    CHECK_INT(faulty.tec, 0);
    CHECK_INT(faulty.rec, 0);
    CHECK_INT(faulty.bus_off_recoveries, 1);
    CHECK_INT(can_node_send(&faulty, &faulty_frame), 0);

    /* Receive errors: +1 each, error-passive at 128. */
    can_node_t deaf;
    can_node_init(&deaf, "DEAF", NULL);
    for (int i = 0; i < 127; i++) {
        can_node_rx_error(&deaf);
    }
    CHECK_INT(deaf.rec, 127);
    CHECK_INT(deaf.state, CAN_STATE_ERROR_ACTIVE);
    can_node_rx_error(&deaf);
    CHECK_INT(deaf.rec, 128);
    CHECK_INT(deaf.state, CAN_STATE_ERROR_PASSIVE);

    /* Successful reception pulls REC back down one at a time. */
    can_bus_t quiet_bus;
    can_node_t sender;
    can_node_t receiver;
    can_bus_init(&quiet_bus);
    can_node_init(&sender, "SENDER", &quiet_bus);
    can_node_init(&receiver, "RECEIVER", &quiet_bus);
    can_node_filter_list(&receiver, 0x100);
    receiver.rec = 5;
    can_node_update_state(&receiver);
    can_frame_t quiet_frame = frame_with(0x100, 8, 0x01);
    CHECK_INT(can_node_send(&sender, &quiet_frame), 0);
    CHECK_INT(can_bus_step(&quiet_bus), 1);
    CHECK_INT(receiver.rx_frames, 1);
    CHECK_INT(receiver.rec, 4);

    /* can_bus_run_until drains every queued frame and advances the clock. */
    can_bus_t run_bus;
    can_node_t run_node;
    can_node_t run_sink;
    can_bus_init(&run_bus);
    can_node_init(&run_node, "RUN", &run_bus);
    can_node_init(&run_sink, "SINK", &run_bus);
    can_node_filter_mask(&run_sink, 0x000, 0x000);
    for (int i = 0; i < 3; i++) {
        can_frame_t f = frame_with((uint32_t)(0x100 + i), 8, (uint8_t)i);
        CHECK_INT(can_node_send(&run_node, &f), 0);
        uint32_t sent = can_bus_run_until(&run_bus, run_bus.now_us + 1000u);
        CHECK_INT(sent, 1);
    }
    CHECK_INT(run_sink.rx_frames, 3);
    CHECK_INT(run_bus.now_us >= 666, 1);
}
