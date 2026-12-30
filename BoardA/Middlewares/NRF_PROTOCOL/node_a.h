#ifndef NODE_A_H
#define NODE_A_H
#include "nrf_protocol.h"

/* A 板组帧与下行命令去重，执行策略由调用方提供。 */
typedef int (*NodeAction)(const NrfCtrlB2A_t *control, void *context);
typedef struct {
    uint8_t tx_seq, last_cmd_ack;
} NodeLink;
void node_report(NodeLink *link, NrfFrame_t *f, const NrfDataA2B_t *sample);
int node_handle(NodeLink *link, const NrfFrame_t *reply, NodeAction apply, void *context);

#endif
