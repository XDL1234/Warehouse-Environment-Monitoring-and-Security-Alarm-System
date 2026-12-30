#include "nrf_protocol.h"
#include <string.h>

static uint8_t checksum(const NrfFrame_t *f)
{
    const uint8_t *p = (const uint8_t *)f;
    unsigned i, sum = 0;
    for (i = 0; i < NRF_FRAME_LEN - 1; ++i) sum += p[i];
    return (uint8_t)sum;
}

uint8_t nrf_next_seq(uint8_t *seq)
{
    if (++*seq == 0) *seq = 1;
    return *seq;
}

void nrf_pack(NrfFrame_t *f, uint8_t type, uint8_t seq, const void *payload)
{
    memset(f, 0, sizeof *f);
    f->head0 = NRF_FRAME_HEAD0;
    f->head1 = NRF_FRAME_HEAD1;
    f->type = type;
    f->seq = seq;
    if (payload && type != FRAME_TYPE_ACK_B2A)
        memcpy(f->payload.raw, payload, sizeof f->payload.raw);
    f->checksum = checksum(f);
}

int nrf_valid(const NrfFrame_t *f, uint8_t type)
{
    static const uint8_t empty_payload[24] = {0};

    return f && f->head0 == NRF_FRAME_HEAD0 && f->head1 == NRF_FRAME_HEAD1 &&
           f->seq && f->type == type && !f->rsv[0] && !f->rsv[1] && !f->rsv[2] &&
           (type != FRAME_TYPE_ACK_B2A ||
            memcmp(f->payload.raw, empty_payload, sizeof(empty_payload)) == 0) &&
           checksum(f) == f->checksum;
}
