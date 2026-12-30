#ifndef __SCHEDULER_H
#define __SCHEDULER_H

#include <stdint.h>

typedef void (*sched_fn_t)(void);

typedef struct
{
    sched_fn_t  fn;         /* 任务函数：必须短小、非阻塞 */
    uint32_t    period_ms;  /* 执行周期(ms) */
    uint32_t    last_ms;    /* 上次执行时刻(内部维护) */
} sched_task_t;

void sched_init(void);                  /* 清空任务表 */
void sched_tick_isr(void);              /* 1ms tick, 由 TIM6 中断调用 */
uint32_t sched_now_ms(void);             /* 当前节拍，允许无符号回绕 */
void sched_add(sched_task_t *t);        /* 注册任务 */
void sched_run(void);                   /* 主循环调用 */

#endif
