#ifndef HOST_BOARD_H
#define HOST_BOARD_H
#include <stdint.h>
extern uint32_t g_sys_ms;
extern uint32_t SystemCoreClock;
typedef struct { uint16_t CNT; } FakeTimer;
extern FakeTimer test_tim4;
#define TIM4 (&test_tim4)
void board_init(void);
void delay_ms(unsigned ms);
int key_poll(uint32_t ms);
void lamps(int a,int b,int c);
#endif
