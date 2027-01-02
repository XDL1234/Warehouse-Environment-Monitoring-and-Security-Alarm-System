/* Three interrupt-driven ports. Replaces the course blocking printf/ESP USART1. */
#include "board.h"
#include "usart.h"
#include <string.h>
#include <stdio.h>
#define RX_SIZE 1024u
#define TX_SIZE 2048u

typedef struct {
    USART_TypeDef *hw;
    volatile uint16_t ri, ro, ti, to;
    volatile unsigned errors;
    uint8_t rx[RX_SIZE], tx[TX_SIZE];
} Uart;
static Uart ports[3];

static void open_port(unsigned n, USART_TypeDef *hw, IRQn_Type irq, GPIO_TypeDef *gpio,
                      uint16_t tx, uint32_t baud)
{
    USART_InitTypeDef u;
    ports[n-1].hw = hw;
    pin(gpio, tx, GPIO_Mode_AF_PP);
    pin(gpio, tx << 1, GPIO_Mode_IPU); /* unplugged AI input remains idle */
    USART_StructInit(&u);
    u.USART_BaudRate = baud;
    USART_Init(hw, &u);
    USART_Cmd(hw, ENABLE);
    USART_ITConfig(hw, USART_IT_RXNE, ENABLE);
    NVIC_SetPriority(irq, n == 3 ? 4 : 5);
    NVIC_EnableIRQ(irq);
}

void uart_init(uint32_t baud)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2 | RCC_APB1Periph_USART3, ENABLE);
    open_port(1, USART1, USART1_IRQn, GPIOA, GPIO_Pin_9, baud);
    open_port(2, USART2, USART2_IRQn, GPIOA, GPIO_Pin_2, baud);
    open_port(3, USART3, USART3_IRQn, GPIOB, GPIO_Pin_10, baud);
}

static void service(Uart *p)
{
    uint32_t status = p->hw->SR;
    if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)) {
        uint8_t ch = (uint8_t)p->hw->DR;
        uint16_t next = (p->ri + 1) & (RX_SIZE - 1);
        if (next == p->ro || (status & 15)) p->errors++;
        else {
            p->rx[p->ri] = ch;
            p->ri = next;
        }
    }
    if ((status & USART_SR_TXE) && (p->hw->CR1 & USART_CR1_TXEIE)) {
        if (p->to == p->ti) p->hw->CR1 &= ~USART_CR1_TXEIE;
        else {
            p->hw->DR = p->tx[p->to];
            p->to = (p->to + 1) & (TX_SIZE - 1);
        }
    }
}
void USART1_IRQHandler(void) { service(&ports[0]); }
void USART2_IRQHandler(void) { service(&ports[1]); }
void USART3_IRQHandler(void) { service(&ports[2]); }

int uart_get(unsigned port)
{
    Uart *p = &ports[port-1];
    uint8_t ch;
    if (p->ro == p->ri) return -1;
    ch = p->rx[p->ro];
    p->ro = (p->ro + 1) & (RX_SIZE - 1);
    return ch;
}

unsigned uart_errors(unsigned port) { return ports[port-1].errors; }

int uart_send(unsigned port, const char *s, unsigned length)
{
    Uart *p = &ports[port-1];
    uint16_t pos = p->ti;
    if (length > ((p->to - pos - 1u) & (TX_SIZE - 1))) {
        p->errors++;
        return 0;
    }
    while (length--) {
        p->tx[pos] = (uint8_t)*s++;
        pos = (pos + 1) & (TX_SIZE - 1);
    }
    p->ti = pos;
    p->hw->CR1 |= USART_CR1_TXEIE;
    return 1;
}
void gw_debug(const char *s) { uart_send(DEBUG_PORT, s, strlen(s)); }

#ifdef __CC_ARM
#pragma import(__use_no_semihosting)
struct __FILE { int handle; };
FILE __stdout;
void _sys_exit(int code) { (void)code; for (;;) {} }
int fputc(int ch, FILE *stream)
{
    char c = (char)ch;
    (void)stream;
    return uart_send(DEBUG_PORT, &c, 1) ? ch : EOF;
}
#endif
