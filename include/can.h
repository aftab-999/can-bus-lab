/* CAN 2.0A frame model shared by the bus simulator and the node firmware. */
#ifndef CAN_H
#define CAN_H

#include <stdint.h>

#define CAN_MAX_DLC 8u
#define CAN_STANDARD_ID_MASK 0x7FFu
#define CAN_BIT_TIME_US 2u /* 500 kbit/s */

typedef struct {
    uint32_t id; /* 11-bit standard identifier */
    uint8_t dlc;
    uint8_t data[CAN_MAX_DLC];
} can_frame_t;

/* A standard data frame with no stuffing: SOF 1, id 11, RTR 1, IDE 1, r0 1,
 * DLC 4, payload 8*dlc, CRC 15, CRC delimiter 1, ACK 1, ACK delimiter 1,
 * EOF 7, intermission 3. */
uint32_t can_frame_bits(uint8_t dlc);
uint32_t can_frame_time_us(uint8_t dlc);

#endif /* CAN_H */
