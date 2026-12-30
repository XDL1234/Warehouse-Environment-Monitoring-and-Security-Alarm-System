#include "node_a.h"


void node_report(NodeLink *link, NrfFrame_t *f, const NrfDataA2B_t *sample)
{
    NrfDataA2B_t copy = *sample;
    copy.last_cmd_ack = link->last_cmd_ack;
    nrf_pack(f, FRAME_TYPE_DATA_A2B, nrf_next_seq(&link->tx_seq), &copy);
}

int node_handle(NodeLink *link, const NrfFrame_t *reply, NodeAction apply, void *context)
{
    if (nrf_valid(reply, FRAME_TYPE_ACK_B2A)) return 1;
    if (!nrf_valid(reply, FRAME_TYPE_CTRL_B2A)) return 0;
    if (reply->seq == link->last_cmd_ack) return 1; /* ACK 丢失后的重发不重复执行 */
    if (!apply || !apply(&reply->payload.b2a, context)) return 0;
    link->last_cmd_ack = reply->seq;
    return 1;
}
