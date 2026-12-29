#ifndef __NRF_PROTOCOL_H
#define __NRF_PROTOCOL_H

#include <stdint.h>

#define PROTO_VER           1       /* 协议版本, 改字段时递增 */

#define PROTO_FRAME_LEN     32      /* 固定帧长 */

/* 帧类型 */
#define PROTO_TYPE_DATA     0x01    /* A->B 数据帧 */
#define PROTO_TYPE_CTRL     0x02    /* B->A 控制帧 */
#define PROTO_TYPE_ACK      0x03    /* 心跳/应答 */

/* 帧格式: [0]=0xAA [1]=0x55 [2]=类型 [3]=序号 [4..27]=数据区 [28..30]=保留 [31]=校验和 */

#endif
