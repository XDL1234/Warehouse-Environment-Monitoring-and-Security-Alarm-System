#ifndef NRF_PROTOCOL_H
#define NRF_PROTOCOL_H

#include <stdint.h>

#define NRF_FRAME_HEAD0      0xAA
#define NRF_FRAME_HEAD1      0x55
#define NRF_FRAME_LEN        32

/* 帧类型定义 */
#define FRAME_TYPE_DATA_A2B  0x01  /* A -> B 周期环境与状态数据帧 */
#define FRAME_TYPE_CTRL_B2A  0x02  /* B -> A 远程/网关控制下发帧 */
#define FRAME_TYPE_ACK_B2A   0x03  /* B -> A 纯心跳应答帧 */

/* 报警标志位定义 (alarm_flags) */
#define ALARM_BIT_FIRE       (1 << 0)  /* bit0: 火情报警 (一级) */
#define ALARM_BIT_GAS        (1 << 1)  /* bit1: 燃气泄漏 (二级) */
#define ALARM_BIT_INTRUDE    (1 << 2)  /* bit2: 夜间闯入 (三级) */
#define ALARM_BIT_TAMPER     (1 << 3)  /* bit3: 门磁/扩展异常 */
#define ALARM_BIT_MUTED      (1 << 7)  /* bit7: 本地处于消音态 */

/* 继电器与布防状态位定义 (device_state) */
#define STATE_BIT_FAN_ON     (1 << 0)  /* bit0: 排风继电器开启 */
#define STATE_BIT_LIGHT_ON   (1 << 1)  /* bit1: 照明继电器开启 */
#define STATE_BIT_ARMED      (1 << 2)  /* bit2: 当前处于布防态(1=夜间/布防, 0=白天/撤防) */
#define STATE_BIT_MANUAL_ARM (1 << 3)  /* bit3: 1=手动/远程强制布撤防, 0=DS1302自动分时 */

/* B -> A 控制命令码定义 (CtrlPayload_t.cmd) */
#define CMD_CLEAR_ALARM      0x01  /* 远程解除报警 / 消音复位 */
#define CMD_TRIGGER_ALARM    0x02  /* 远程触发声光报警 (演练/AI视觉确认险情联动) */
#define CMD_FORCE_ARM        0x03  /* 强制进入布防模式 */
#define CMD_FORCE_DISARM     0x04  /* 强制撤防 (或巡更员刷白卡临时撤防 param_u8=豁免秒数) */
#define CMD_AUTO_ARM_MODE    0x05  /* 恢复按 DS1302 昼夜自动布防 */
#define CMD_SET_THRESHOLD    0x06  /* 远程修改报警阈值 (gas_th, temp_th_x10) */
#define CMD_CTRL_RELAY       0x07  /* 远程控制排风/照明继电器 (param_u8: bit0排风, bit1照明) */

#pragma pack(push, 1)

/* 0x01: A -> B 数据区 (严格 24 字节) */
typedef struct {
    int16_t  temp_x10;          /* [0..1] 温度 * 10，如 256 = 25.6℃ */
    uint8_t  humi;              /* [2]    湿度 %RH (0~100) */
    uint8_t  sub_sensor;        /* [3]    辅助值 (光照百分比或NTC温升率，未使用填0) */
    uint16_t gas_adc;           /* [4..5] MQ-2 ADC 采样值 (0~4095) */
    uint8_t  flame;             /* [6]    火焰检测 (0=无, 1=有火焰) */
    uint8_t  pir;               /* [7]    人体红外 (0=无人, 1=有人活动) */
    uint8_t  alarm_flags;       /* [8]    报警位图: bit0火情, bit1燃气, bit2闯入 */
    uint8_t  device_state;      /* [9]    状态位图: bit0排风, bit1照明, bit2布防态, bit3手动覆盖 */
    uint16_t gas_threshold;     /* [10..11] A板当前燃气报警阈值 */
    int16_t  temp_threshold_x10;/* [12..13] A板当前温度报警阈值 * 10 */
    uint8_t  rtc_time[6];       /* [14..19] DS1302时间: [年(0~99), 月, 日, 时, 分, 秒] */
    uint8_t  last_cmd_ack;      /* [20]   A板最近成功执行的B板控制帧 seq 序号 */
    uint8_t  reserved[3];       /* [21..23] 预留填 0 */
} NrfDataA2B_t;

/* 0x02: B -> A 控制区 (严格 24 字节) */
typedef struct {
    uint8_t  cmd;               /* [0]    控制命令码 CMD_xxx */
    uint8_t  param_u8;          /* [1]    单字节参数 (豁免秒数 / 继电器位 / 报警级别) */
    uint16_t gas_th;            /* [2..3] 设定燃气阈值 (CMD_SET_THRESHOLD 时有效) */
    int16_t  temp_th_x10;       /* [4..5] 设定温度阈值*10 (CMD_SET_THRESHOLD 时有效) */
    uint8_t  card_uid[4];       /* [6..9] B板最近刷卡卡号 (可选同步) */
    uint8_t  ai_event;          /* [10]   AI视觉事件码 (0=无, 1=视觉火情, 2=视觉闯入) */
    uint8_t  reserved[13];      /* [11..23] 预留填 0 */
} NrfCtrlB2A_t;

/* 32 字节完整无线帧 */
typedef struct {
    uint8_t  head0;             /* [0] 固定 0xAA */
    uint8_t  head1;             /* [1] 固定 0x55 */
    uint8_t  type;              /* [2] 0x01 / 0x02 / 0x03 */
    uint8_t  seq;               /* [3] 帧序号 (每发一帧递增, 1~255 循环) */
    union {
        uint8_t      raw[24];
        NrfDataA2B_t a2b;
        NrfCtrlB2A_t b2a;
    } payload;                  /* [4..27] 24字节载荷 */
    uint8_t  rsv[3];            /* [28..30] 保留填 0 */
    uint8_t  checksum;          /* [31] 前 31 字节 (偏移0..30) 算术累加和取低 8 位 */
} NrfFrame_t;

#pragma pack(pop)

/* 编译期静态断言：确保结构体严格等于 32 字节 */
typedef char assert_nrf_frame_size[(sizeof(NrfFrame_t) == 32) ? 1 : -1];

typedef char assert_data_size[(sizeof(NrfDataA2B_t)==24) ? 1 : -1];
typedef char assert_ctrl_size[(sizeof(NrfCtrlB2A_t)==24) ? 1 : -1];

#define NRF_CHANNEL 40u
#define NRF_ADDRESS "WHSE1"
#define NRF_REPORT_MS 500u
#define NRF_REPLY_MS 3u
#define NRF_LOST_MS 3000u
#define NRF_MAX_RETRY 3u
uint8_t nrf_next_seq(uint8_t *seq);
void nrf_pack(NrfFrame_t *frame, uint8_t type, uint8_t seq, const void *payload);
int nrf_valid(const NrfFrame_t *frame, uint8_t type);

#endif
