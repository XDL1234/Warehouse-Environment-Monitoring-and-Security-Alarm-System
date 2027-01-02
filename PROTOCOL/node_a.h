#ifndef NODE_A_H
#define NODE_A_H
#include "nrf_protocol.h"

/* The A team can use just these two functions with its own actuator policy. */
typedef int (*NodeAction)(const NrfCtrlB2A_t *control, void *context);
typedef struct {
    uint8_t tx_seq, last_cmd_ack;
} NodeLink;
void node_report(NodeLink *link, NrfFrame_t *f, const NrfDataA2B_t *sample);
int node_handle(NodeLink *link, const NrfFrame_t *reply, NodeAction apply, void *context);

/* Sensor and actuator model for wired/over-the-air bench tests only. */
typedef struct {
    NodeLink link;
    NrfDataA2B_t data;
    uint32_t exempt_begin, now;
    uint8_t sensor_alarms, triggered, exempt_seconds, muted, prev_alarms;
} DemoNode;
void demo_init(DemoNode *d);
void demo_report(DemoNode *d, uint32_t now, NrfFrame_t *f);
void demo_handle(DemoNode *d, uint32_t now, const NrfFrame_t *f);
#endif
