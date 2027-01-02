#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H
/* Four byte UIDs, in reader byte order. Replace zeros and raise INITIAL_COUNT.
   Empty by default: no unknown card is authorised at power-on. */
#define INITIAL_COUNT 0
#define INITIAL_CARDS { {0,0,0,0}, {0,0,0,0}, {0,0,0,0} }
#define DEFAULT_TIME {26,12,29,9,0,0}
#define EXEMPT_SECONDS 30
#define FACE_ID 101u
#define ALLOW_AI_UART 1
#define OLED_ADDR 0x3Cu
#define OLED_X_OFFSET 0
#endif
