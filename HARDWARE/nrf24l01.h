#ifndef NRF_RADIO_H
#define NRF_RADIO_H
#include "nrf_protocol.h"
int radio_init(void);
int radio_read(NrfFrame_t *f);
int radio_write(const NrfFrame_t *f, uint32_t now);
int radio_service(uint32_t now);
int radio_ready(void);
void radio_flush(void);
void radio_pause(void);
#endif
