#ifndef RC522_SPI_H
#define RC522_SPI_H
#include <stdint.h>
uint8_t reader_init(void);
int reader_poll(uint32_t now, uint8_t uid[4]);
#endif
