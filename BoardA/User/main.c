#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/delay/delay.h"
#include "./SYSTEM/usart/usart.h"
#include "board_init.h"
#include "board_app.h"
#include "scheduler.h"

int main(void)
{
    board_init();

    while (1)
    {
        board_app_poll();
        sched_run();
    }
}
