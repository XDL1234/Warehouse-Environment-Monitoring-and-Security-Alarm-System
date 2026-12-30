#include "./BSP/FLAME/flame.h"
#include "pin_config.h"

void flame_init(void)
{
    FLAME_GPIO_CLK_ENABLE();
    sys_gpio_set(FLAME_GPIO_PORT, FLAME_GPIO_PIN, SYS_GPIO_MODE_IN,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID,
                 FLAME_ACTIVE_LEVEL ? SYS_GPIO_PUPD_PD : SYS_GPIO_PUPD_PU);
}

uint8_t flame_read(void)
{
    return sys_gpio_pin_get(FLAME_GPIO_PORT, FLAME_GPIO_PIN) == FLAME_ACTIVE_LEVEL;
}
