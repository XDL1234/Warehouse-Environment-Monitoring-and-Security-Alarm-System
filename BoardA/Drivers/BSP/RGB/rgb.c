#include "./BSP/RGB/rgb.h"
#include "pin_config.h"

void rgb_set(uint8_t red, uint8_t green, uint8_t blue)
{
    sys_gpio_pin_set(RGB_R_GPIO_PORT, RGB_R_GPIO_PIN, red ? RGB_ACTIVE_LEVEL : !RGB_ACTIVE_LEVEL);
    sys_gpio_pin_set(RGB_G_GPIO_PORT, RGB_G_GPIO_PIN, green ? RGB_ACTIVE_LEVEL : !RGB_ACTIVE_LEVEL);
    sys_gpio_pin_set(RGB_B_GPIO_PORT, RGB_B_GPIO_PIN, blue ? RGB_ACTIVE_LEVEL : !RGB_ACTIVE_LEVEL);
}

void rgb_init(void)
{
    RGB_GPIO_CLK_ENABLE();
    rgb_set(0, 0, 0);
    sys_gpio_set(RGB_R_GPIO_PORT, RGB_R_GPIO_PIN, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
    sys_gpio_set(RGB_G_GPIO_PORT, RGB_G_GPIO_PIN, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
    sys_gpio_set(RGB_B_GPIO_PORT, RGB_B_GPIO_PIN, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
}
