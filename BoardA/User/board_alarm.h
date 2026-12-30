#ifndef BOARD_A_ALARM_H
#define BOARD_A_ALARM_H

#include "./NRF_PROTOCOL/nrf_protocol.h"

typedef struct
{
    uint32_t changed_at;
    uint8_t candidate, value;
} alarm_input_t;

typedef struct
{
    alarm_input_t gas, motion;
    uint32_t exempt_at;
    uint16_t gas_threshold;
    int16_t temp_threshold_x10;
    uint8_t exempt_seconds, arm_mode, remote_flags, last_flags, muted, manual_outputs;
    uint8_t armed, alarm_flags;
} board_alarm_t;

void board_alarm_init(board_alarm_t *alarm);
void board_alarm_update(board_alarm_t *alarm, uint32_t now, uint8_t gas_valid,
                        uint16_t gas, uint8_t local_fire, uint8_t motion,
                        uint8_t time_valid, uint8_t hour);
int board_alarm_apply(board_alarm_t *alarm, const NrfCtrlB2A_t *command,
                      uint32_t now);
uint8_t board_alarm_outputs(const board_alarm_t *alarm);
uint8_t board_alarm_state(const board_alarm_t *alarm);

#endif
