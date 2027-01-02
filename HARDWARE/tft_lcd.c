#include "stm32f10x.h"
#include "stm32f10x_fsmc.h"
#include "delay.h"
#include "tft_lcd.h"

/* FSMC Bank1 NE4，16 位半字总线：外部 A10 (RS) 对应 CPU 地址位 11。 */
#define LCD_REGISTER    (*(volatile uint16_t *)0x6C000000UL)
#define LCD_DATA        (*(volatile uint16_t *)0x6C000800UL)

static uint16_t tft_id_raw;   /* Keil Watch 可查看 DB00、DC00 的原始读数。 */

static void bus_init(void)
{
    GPIO_InitTypeDef io;
    FSMC_NORSRAMInitTypeDef bank = {0};
    FSMC_NORSRAMTimingInitTypeDef read = {0}, write = {0};
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOD |
                           RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOG, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    io.GPIO_Speed = GPIO_Speed_50MHz;
    io.GPIO_Mode = GPIO_Mode_Out_PP;
    io.GPIO_Pin = GPIO_Pin_0;                   /* PB0 = BL，高电平开启背光。 */
    GPIO_ResetBits(GPIOB, GPIO_Pin_0);
    GPIO_Init(GPIOB, &io);

    io.GPIO_Mode = GPIO_Mode_AF_PP;
    io.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_4 | GPIO_Pin_5 |
                  GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOD, &io);
    io.GPIO_Pin = GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                  GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOE, &io);
    io.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_12;     /* PG0 = RS，PG12 = CS。 */
    GPIO_Init(GPIOG, &io);

    /* 异步 SRAM 模式 A，读时序较慢，保证 ID 数据有足够的建立时间。 */
    read.FSMC_AddressSetupTime = 3;
    read.FSMC_DataSetupTime = 24;
    read.FSMC_BusTurnAroundDuration = 2;
    write.FSMC_AddressSetupTime = 2;
    write.FSMC_DataSetupTime = 6;
    bank.FSMC_Bank = FSMC_Bank1_NORSRAM4;
    bank.FSMC_MemoryType = FSMC_MemoryType_SRAM;
    bank.FSMC_MemoryDataWidth = FSMC_MemoryDataWidth_16b;
    bank.FSMC_WriteOperation = FSMC_WriteOperation_Enable;
    bank.FSMC_ExtendedMode = FSMC_ExtendedMode_Enable;
    bank.FSMC_ReadWriteTimingStruct = &read;
    bank.FSMC_WriteTimingStruct = &write;
    FSMC_NORSRAMInit(&bank);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM4, ENABLE);
}

static void command(uint16_t address)
{
    LCD_REGISTER = address;
}

static void data16(uint16_t value)
{
    LCD_DATA = value;
}

static uint8_t read_reg(uint16_t address)
{
    command(address);
    return (uint8_t)LCD_DATA;
}

static void write_reg(uint16_t address, uint8_t value)
{
    command(address);
    data16(value);
}

/* 电源与扫描参数来自战舰 STM32 的 NT35510 配套例程。每个参数单独寻址。 */
typedef struct {
    uint16_t first;
    uint8_t count;
    uint8_t value[5];
} RegGroup;

static const RegGroup power[] = {
    {0xF000,5,{0x55,0xAA,0x52,0x08,0x01}},  /* 扩展寄存器，第 1 页 */
    {0xB000,3,{0x0D,0x0D,0x0D}}, {0xB600,3,{0x34,0x34,0x34}},
    {0xB100,3,{0x0D,0x0D,0x0D}}, {0xB700,3,{0x34,0x34,0x34}},
    {0xB200,3,{0x00,0x00,0x00}}, {0xB800,3,{0x24,0x24,0x24}},
    {0xBF00,1,{0x01}},           {0xB300,3,{0x0F,0x0F,0x0F}},
    {0xB900,3,{0x34,0x34,0x34}}, {0xB500,3,{0x08,0x08,0x08}},
    {0xC200,1,{0x03}},           {0xBA00,3,{0x24,0x24,0x24}},
    {0xBC00,3,{0x00,0x78,0x00}}, {0xBD00,3,{0x00,0x78,0x00}},
    {0xBE00,2,{0x00,0x64}}
};

static const uint16_t gamma_curve[] = {
    0x0033,0x0034,0x003A,0x004A,0x005C,0x0081,0x00A6,0x00E5,0x0113,
    0x0154,0x0182,0x01CA,0x0200,0x0201,0x0234,0x0267,0x0284,0x02A4,
    0x02B7,0x02CF,0x02DE,0x02F2,0x02FE,0x0310,0x0333,0x036D
};

static const RegGroup scan[] = {
    {0xF000,5,{0x55,0xAA,0x52,0x08,0x00}},  /* 第 0 页 */
    {0xB100,2,{0xCC,0x00}}, {0xB600,1,{0x05}}, {0xB700,2,{0x70,0x70}},
    {0xB800,4,{0x01,0x03,0x03,0x03}}, {0xBC00,3,{0x02,0x00,0x00}},
    {0xC900,5,{0xD0,0x02,0x50,0x50,0x50}},
    {0x3500,1,{0x00}}, {0x3A00,1,{0x55}}, {0x3600,1,{0x00}}  /* RGB565，竖屏 */
};

static void write_groups(const RegGroup *groups, unsigned int count)
{
    unsigned int i, j;
    for (i = 0; i < count; ++i)
        for (j = 0; j < groups[i].count; ++j)
            write_reg((uint16_t)(groups[i].first + j), groups[i].value[j]);
}

static void panel_init(void)
{
    unsigned int base, i;
    command(0x0100);  /* 软件复位，支持仅复位 MCU 后重新进入。 */
    delay_ms(150);
    write_groups(power, sizeof(power) / sizeof(power[0]));
    for (base = 0xD100; base <= 0xD600; base += 0x100)
    {
        for (i = 0; i < sizeof(gamma_curve) / sizeof(gamma_curve[0]); ++i)
        {
            uint16_t reg = (uint16_t)(base + 2U * i);
            write_reg(reg, (uint8_t)(gamma_curve[i] >> 8));
            write_reg(reg + 1U, (uint8_t)gamma_curve[i]);
        }
    }
    write_groups(scan, sizeof(scan) / sizeof(scan[0]));
    command(0x1100);  /* Sleep Out */
    delay_ms(120);
    command(0x2900);  /* Display On */
    delay_ms(20);
}

static void set_range(uint16_t reg, uint16_t start, uint16_t end)
{
    write_reg(reg,      (uint8_t)(start >> 8));
    write_reg(reg + 1U, (uint8_t)start);
    write_reg(reg + 2U, (uint8_t)(end >> 8));
    write_reg(reg + 3U, (uint8_t)end);
}

static void window(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    set_range(0x2A00, x, (uint16_t)(x + width - 1U));
    set_range(0x2B00, y, (uint16_t)(y + height - 1U));
    command(0x2C00);
}


/* Preserve the Lab 9 portrait scan, gamma, pin assignment and ID checks.
   Only one cold start. Keep the backlight off until the panel is valid. */
uint16_t tft_id(void) { return tft_id_raw; }

int tft_init(void)
{
    unsigned i;
    bus_init();
    delay_ms(100);
    (void)read_reg(0xDA00);
    tft_id_raw = (uint16_t)(read_reg(0xDB00) << 8);
    tft_id_raw |= read_reg(0xDC00);
    if (tft_id_raw != 0x8000u && tft_id_raw != 0x5510u) return 0;
    panel_init();
    window(0, 0, LCD_WIDTH, LCD_HEIGHT);
    for (i = 0; i < LCD_WIDTH * LCD_HEIGHT; ++i) data16(0x0928);
    GPIO_SetBits(GPIOB, GPIO_Pin_0);
    return 1;
}

void tft_lines(unsigned y, const uint16_t *pixels, unsigned count)
{
    unsigned n;
    if (!count || y >= LCD_HEIGHT || count > LCD_HEIGHT - y) return;
    window(0, (uint16_t)y, LCD_WIDTH, (uint16_t)count);
    n = LCD_WIDTH * count;
    while (n--) data16(*pixels++);
}
