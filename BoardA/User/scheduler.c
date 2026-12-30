#include "scheduler.h"

#define SCHED_MAX_TASK      8

static volatile uint32_t s_tick;
static sched_task_t *s_tasks[SCHED_MAX_TASK];
static uint8_t s_cnt;

void sched_init(void)
{
    s_tick = 0;
    s_cnt  = 0;
}

void sched_tick_isr(void)
{
    s_tick++;
}

uint32_t sched_now_ms(void)
{
    return s_tick;
}

void sched_add(sched_task_t *t)
{
    if (s_cnt < SCHED_MAX_TASK)
    {
        t->last_ms = s_tick;
        s_tasks[s_cnt++] = t;
    }
}

void sched_run(void)
{
    uint32_t now = s_tick;
    uint8_t i;

    for (i = 0; i < s_cnt; i++)
    {
        sched_task_t *t = s_tasks[i];

        if ((uint32_t)(now - t->last_ms) >= t->period_ms)
        {
            t->last_ms += t->period_ms;     /* 固定节拍, 不累计漂移 */
            t->fn();
        }
    }
}
