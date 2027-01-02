#ifndef PATROL_LOG_H
#define PATROL_LOG_H
#include <stdint.h>
void log_storage_init(void);
void log_storage_poll(uint32_t now);
void log_storage_retry(void);
#endif
