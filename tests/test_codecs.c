#include <string.h>

#include "can.h"
#include "dbc_codecs.h"
#include "test.h"

void test_codecs(void)
{
    /* Layout comes from the DBC: ENGINE_SPEED at bit 0, 16 bits, 0.25 rpm. */
    engine_status_t engine;
    engine.engine_speed = 3000.0f;  /* raw 12000 = 0x2EE0 */
    engine.coolant_temp = 90.0f;    /* raw 130 = 0x82 */
    engine.throttle_pos = 50.0f;    /* raw 125 = 0x7D */

    uint8_t data[CAN_MAX_DLC];
    uint8_t dlc = dbc_engine_status_pack(data, &engine);
    CHECK_INT(dlc, 8);
    CHECK_INT(data[0], 0xE0);
    CHECK_INT(data[1], 0x2E);
    CHECK_INT(data[2], 0x82);
    CHECK_INT(data[3], 0x7D);
    CHECK_INT(data[4], 0x00);

    engine_status_t back;
    CHECK_INT(dbc_engine_status_unpack(&back, data, dlc), 0);
    CHECK_NEAR(back.engine_speed, 3000.0f, 0.001);
    CHECK_NEAR(back.coolant_temp, 90.0f, 0.001);
    CHECK_NEAR(back.throttle_pos, 50.0f, 0.001);

    /* Offset -40: -40 degC is raw zero. */
    engine.coolant_temp = -40.0f;
    dlc = dbc_engine_status_pack(data, &engine);
    CHECK_INT(data[2], 0x00);
    CHECK_INT(dbc_engine_status_unpack(&back, data, dlc), 0);
    CHECK_NEAR(back.coolant_temp, -40.0f, 0.001);

    /* Values above the raw range saturate at the raw maximum. */
    engine.engine_speed = 20000.0f;
    dlc = dbc_engine_status_pack(data, &engine);
    CHECK_INT(data[0], 0xFF);
    CHECK_INT(data[1], 0xFF);
    CHECK_INT(dbc_engine_status_unpack(&back, data, dlc), 0);
    CHECK_NEAR(back.engine_speed, 16383.75f, 0.001);

    /* A frame whose length does not match the DBC is rejected. */
    CHECK_INT(dbc_engine_status_unpack(&back, data, 7), -1);
    CHECK_INT(dbc_engine_status_unpack(NULL, data, 8), -1);

    /* BODY_STATUS: single bits at the DBC positions. */
    body_status_t body;
    memset(&body, 0, sizeof(body));
    body.door_fl = 1.0f;         /* bit 0 */
    body.headlights = 1.0f;      /* bit 4 */
    body.seatbelt_buckled = 1.0f; /* bit 6 */
    dlc = dbc_body_status_pack(data, &body);
    CHECK_INT(dlc, 2);
    CHECK_INT(data[0], 0x51); /* 0b01010001 */
    CHECK_INT(data[1], 0x00);

    body_status_t body_back;
    CHECK_INT(dbc_body_status_unpack(&body_back, data, dlc), 0);
    CHECK_NEAR(body_back.door_fl, 1.0f, 0.001);
    CHECK_NEAR(body_back.door_fr, 0.0f, 0.001);
    CHECK_NEAR(body_back.headlights, 1.0f, 0.001);
    CHECK_NEAR(body_back.turn_indicator, 0.0f, 0.001);
    CHECK_NEAR(body_back.seatbelt_buckled, 1.0f, 0.001);

    /* DASHBOARD_STATUS: lamp in bit 0, three-bit fault code above it. */
    dashboard_status_t dash;
    dash.warning_lamp = 1.0f;
    dash.fault_code = 3.0f;
    dlc = dbc_dashboard_status_pack(data, &dash);
    CHECK_INT(dlc, 1);
    CHECK_INT(data[0], 0x07); /* 0b00000111 */

    dashboard_status_t dash_back;
    CHECK_INT(dbc_dashboard_status_unpack(&dash_back, data, dlc), 0);
    CHECK_NEAR(dash_back.warning_lamp, 1.0f, 0.001);
    CHECK_NEAR(dash_back.fault_code, 3.0f, 0.001);

    /* The generated metadata has to agree with what the DBC declares. */
    CHECK_INT(dbc_message_count, 3);
    CHECK_INT(dbc_signal_count, 12);
    CHECK_INT(dbc_messages[0].id, 0x100);
    CHECK_INT(dbc_messages[0].dlc, 8);
    CHECK_INT(dbc_messages[0].signal_count, 3);
    CHECK_INT(dbc_messages[1].id, 0x200);
    CHECK_INT(dbc_messages[1].dlc, 2);
    CHECK_INT(dbc_messages[1].signal_count, 7);
    CHECK_INT(dbc_messages[2].id, 0x300);
    CHECK_INT(dbc_messages[2].dlc, 1);
    CHECK_INT(dbc_messages[2].signal_count, 2);

    CHECK_INT(dbc_signals[0].start, 0);
    CHECK_INT(dbc_signals[0].length, 16);
    CHECK_NEAR(dbc_signals[0].factor, 0.25, 0.0001);
    CHECK_INT(dbc_signals[1].start, 16);
    CHECK_INT(dbc_signals[1].length, 8);
    CHECK_NEAR(dbc_signals[1].offset, -40.0, 0.0001);
    CHECK_INT(dbc_signals[9].start, 6); /* SEATBELT_BUCKLED */
    CHECK_INT(dbc_signals[9].length, 1);
}
