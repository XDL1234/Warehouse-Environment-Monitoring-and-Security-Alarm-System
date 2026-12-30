#include "./BSP/PIR/pir.h"
#include "pin_config.h"

void pir_init(void)
{
    PIR_GPIO_CLK_ENABLE();
    sys_gpio_set(PIR_GPIO_PORT, PIR_GPIO_PIN, SYS_GPIO_MODE_IN,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_PD);
}

uint8_t pir_read(void)
{
    return sys_gpio_pin_get(PIR_GPIO_PORT, PIR_GPIO_PIN);
}
