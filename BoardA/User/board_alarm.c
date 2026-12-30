#include "board_alarm.h"
#include <string.h>

#define ARM_AUTO        0
#define ARM_FORCED_ON   1
#define ARM_FORCED_OFF  2
#define GAS_HYSTERESIS  50U
#define GAS_STABLE_MS   200U
#define MOTION_STABLE_MS 60U

static void update_input(alarm_input_t *input, uint8_t value, uint32_t now, uint32_t stable_ms)
{
    if (value != input->candidate)
    {
        input->candidate = value;
        input->changed_at = now;
    }
    if (now - input->changed_at >= stable_ms)
    {
        input->value = value;
    }
}

void board_alarm_init(board_alarm_t *alarm)
{
    memset(alarm, 0, sizeof(*alarm));
    alarm->gas_threshold = 1200;
    alarm->temp_threshold_x10 = 450;
}

void board_alarm_update(board_alarm_t *alarm, uint32_t now, uint8_t gas_valid,
                        uint16_t gas, uint8_t local_fire, uint8_t motion,
                        uint8_t time_valid, uint8_t hour)
{
    uint16_t gas_limit = alarm->gas_threshold;
    uint8_t flags;

    if (gas_valid)
    {
        if (alarm->gas.value && gas_limit > GAS_HYSTERESIS)
        {
            gas_limit -= GAS_HYSTERESIS;
        }
        update_input(&alarm->gas, gas >= gas_limit, now, GAS_STABLE_MS);
    }
    else
    {
        /* 采样失败时保留已判定的险情，重新开始等待下一次有效变化。 */
        alarm->gas.candidate = alarm->gas.value;
    }
    update_input(&alarm->motion, motion, now, MOTION_STABLE_MS);

    if (now - alarm->exempt_at >= (uint32_t)alarm->exempt_seconds * 1000U)
    {
        alarm->exempt_seconds = 0;
    }
    alarm->armed = alarm->arm_mode == ARM_FORCED_ON ||
                   (alarm->arm_mode == ARM_AUTO && time_valid && (hour < 8 || hour >= 20));

    if (!alarm->armed || alarm->exempt_seconds)
    {
        alarm->remote_flags &= ~ALARM_BIT_INTRUDE;
    }
    flags = alarm->remote_flags;
    if (local_fire)
    {
        flags |= ALARM_BIT_FIRE;
    }
    if (alarm->gas.value)
    {
        flags |= ALARM_BIT_GAS;
    }
    if (alarm->armed && !alarm->exempt_seconds && alarm->motion.value)
    {
        flags |= ALARM_BIT_INTRUDE;
    }
    if (!flags || (flags & ~alarm->last_flags))
    {
        alarm->muted = 0;
    }
    alarm->last_flags = flags;
    alarm->alarm_flags = flags | (alarm->muted ? ALARM_BIT_MUTED : 0);
}

int board_alarm_apply(board_alarm_t *alarm, const NrfCtrlB2A_t *command, uint32_t now)
{
    switch (command->cmd)
    {
        case CMD_CLEAR_ALARM:
            alarm->remote_flags = 0;
            alarm->muted = 1;
            return 1;
        case CMD_TRIGGER_ALARM:
            if (command->ai_event > 2 ||
                (command->ai_event == 2 && (!alarm->armed || alarm->exempt_seconds)))
            {
                return 0;
            }
            alarm->remote_flags |= command->ai_event == 1 ? ALARM_BIT_FIRE :
                                   command->ai_event == 2 ? ALARM_BIT_INTRUDE : ALARM_BIT_TAMPER;
            alarm->muted = 0;
            return 1;
        case CMD_FORCE_ARM:
            alarm->arm_mode = ARM_FORCED_ON;
            alarm->exempt_seconds = 0;
            return 1;
        case CMD_FORCE_DISARM:
            alarm->exempt_seconds = command->param_u8;
            alarm->exempt_at = now;
            if (!command->param_u8)
            {
                alarm->arm_mode = ARM_FORCED_OFF;
            }
            return 1;
        case CMD_AUTO_ARM_MODE:
            alarm->arm_mode = ARM_AUTO;
            alarm->exempt_seconds = 0;
            return 1;
        case CMD_SET_THRESHOLD:
            if (command->gas_th > 4095 || command->temp_th_x10 < -400 ||
                command->temp_th_x10 > 1250)
            {
                return 0;
            }
            alarm->gas_threshold = command->gas_th;
            alarm->temp_threshold_x10 = command->temp_th_x10;
            return 1;
        case CMD_CTRL_RELAY:
            if ((command->param_u8 & ~(STATE_BIT_FAN_ON | STATE_BIT_LIGHT_ON)) ||
                (alarm->alarm_flags & (ALARM_BIT_FIRE | ALARM_BIT_GAS)))
            {
                return 0;
            }
            alarm->manual_outputs = command->param_u8;
            return 1;
        default:
            return 0;
    }
}

uint8_t board_alarm_outputs(const board_alarm_t *alarm)
{
    return alarm->manual_outputs | (alarm->gas.value ? STATE_BIT_FAN_ON : 0);
}

uint8_t board_alarm_state(const board_alarm_t *alarm)
{
    return (alarm->armed ? STATE_BIT_ARMED : 0) |
           (alarm->arm_mode != ARM_AUTO ? STATE_BIT_MANUAL_ARM : 0);
}
