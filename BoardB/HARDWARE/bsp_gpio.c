#include "board.h"

volatile uint32_t g_sys_ms;
void TIM4_IRQHandler(void)
{
    TIM4->SR = 0;
    ++g_sys_ms;
}

void pin(GPIO_TypeDef *port, uint16_t mask, GPIOMode_TypeDef mode)
{
    GPIO_InitTypeDef g;
    g.GPIO_Pin = mask;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    g.GPIO_Mode = mode;
    GPIO_Init(port, &g);
}

void lamps(int cloud, int rf, int buzz)
{
    PBout(5) = !cloud;
    PEout(5) = !rf;
    PBout(8) = !!buzz;
}

void board_init(void)
{
    TIM_TimeBaseInitTypeDef t;
    SystemCoreClockUpdate();
    delay_init(); /* SysTick is used only by the microsecond delays */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOA |
        RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOD |
        RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOG, ENABLE);
    GPIO_SetBits(GPIOB, GPIO_Pin_12 | GPIO_Pin_5);
    GPIO_SetBits(GPIOE, GPIO_Pin_5);
    pin(GPIOB, GPIO_Pin_12 | GPIO_Pin_5 | GPIO_Pin_8, GPIO_Mode_Out_PP);
    PBout(12) = 1;
    pin(GPIOE, GPIO_Pin_5, GPIO_Mode_Out_PP);
    pin(GPIOE, GPIO_Pin_4 | GPIO_Pin_3 | GPIO_Pin_2, GPIO_Mode_IPU);
    pin(GPIOA, GPIO_Pin_0, GPIO_Mode_IPD);
    lamps(0, 0, 0);

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
    TIM_TimeBaseStructInit(&t);
    t.TIM_Prescaler = (uint16_t)(SystemCoreClock / 1000000 - 1);
    t.TIM_Period = 999;
    TIM_TimeBaseInit(TIM4, &t);
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);
    NVIC_SetPriority(TIM4_IRQn, 1);
    NVIC_EnableIRQ(TIM4_IRQn);
    TIM_Cmd(TIM4, ENABLE);
}

/* Events: K0..K2 on press, WK short on release or long exactly once. */
int key_poll(uint32_t now)
{
    static uint8_t sample, stable, long_sent;
    static uint32_t changed, pressed;
    uint8_t raw = (uint8_t)(!PEin(4) | (!PEin(3) << 1) | (!PEin(2) << 2) | (PAin(0) << 3));
    if (raw != sample) { sample = raw; changed = now; }
    if (sample != stable && now - changed >= 25) {
        uint8_t diff = sample ^ stable;
        stable = sample;
        if (diff & 8) {
            if (stable & 8) { pressed = now; long_sent = 0; }
            else if (!long_sent) return 3;
        }
        if (diff & stable & 1) return 0;
        if (diff & stable & 2) return 1;
        if (diff & stable & 4) return 2;
    }
    if ((stable & 8) && !long_sent && now - pressed >= 2000) {
        long_sent = 1;
        return 4;
    }
    return -1;
}
