# 固件文件存放规则

本规则适用于 `BoardA/` 和 `BoardB/`。两板工程采用不同的底层库与目录结构，先根据任务确定需要修改的板卡工程，再按文件职责选择对应工程内的目录。

## `BoardA/`（现场采集与本地联动工程）

| 目录 | 存放内容 |
| --- | --- |
| `User/` | 程序入口、初始化编排、调度器、业务任务与状态。新增业务按模块建文件，例如采集任务和告警策略。 |
| `Config/` | 板级硬件映射，例如引脚、外设通道和片选分配。新增引脚映射放入 `pin_config.h`。 |
| `Drivers/BSP/<外设>/` | 外设驱动及其头文件，例如传感器读写、显示屏刷新和无线收发。 |
| `Drivers/SYSTEM/` | 时钟、GPIO、NVIC、延时、基础串口等 MCU 通用支持。 |
| `Drivers/CMSIS/` | 芯片和内核定义、启动文件。 |
| `Middlewares/<模块>/` | 独立于具体外设的协议与通用组件。例如 NRF 帧的编解码和校验放入 `NRF_PROTOCOL/`。 |
| `Projects/MDK-ARM/` | Keil 工程配置。新增需要独立编译的源文件时，在本工程的 `.uvprojx` 中登记。 |
| `Output/` | 构建生成的文件（不入库）。 |

## `BoardB/`（门口网关、双屏交互与云端上报工程）

| 目录 | 存放内容 |
| --- | --- |
| `USER/` | 程序入口与串口控制台（`main.c`）、板级与云端编译期配置（`board_config.h`、`esp_config.h`，提交时保持空凭据）、芯片配置头以及 Keil 工程 `BoardB_Gateway.uvprojx`。新增需编译的源文件在此 `.uvprojx` 中登记。 |
| `APP/` | 网关核心状态机与上下行控制编排（`gateway_app.c`、`gateway_state.c`、`cloud_control.c`）、LCD／OLED 双屏界面与字模（`lcd_ui.c`、`oled_ui.c`、`display.c`、`ui_font.inc`）、ESP8266 云端通信（`esp_aliyun.c`）、巡更日志（`patrol_log.c`）和视觉串口解析（`ai_vision.c`）。 |
| `HARDWARE/` | B 板外设驱动与板级 IO（`bsp_gpio.c`、`nrf24l01.c`、`oled_i2c.c`、`tft_lcd.c`、`rc522_spi.c`、`sd_disk.c`）。 |
| `PROTOCOL/` | 独立于具体硬件的 32 字节 nRF24L01 帧编解码、校验与节点会话协议（`nrf_protocol.c`、`node_a.c`）。 |
| `SYSTEM/` | 延时、系统时钟／位带与三路串口中断环形缓冲（`delay/`、`sys/`、`usart/`）。 |
| `CORE/`、`STM32F10x_FWLib/` | Cortex-M3 内核定义、启动文件（`startup_stm32f10x_hd.s`）与 STM32F10x 标准外设库 3.5.0（`inc/`、`src/`）。 |
| `FATFS/` | FatFs 文件系统组件。 |
| `DOC/`、`B板联调台.html` | B 板接线与云端联调说明、A 板协议对接说明、双屏离线预览及浏览器 Web Serial 联调台。 |
| `TEST/`、`TOOLS/` | 主机 GCC 回归测试与前端面板检查脚本（`TEST/`），以及 Keil 批处理重建、HEX 向量校验与字模生成脚本（`TOOLS/`）。 |
| `A_DEMO/` | 无线往返台架演示工程（`NodeA_RadioTest.uvprojx`），仅在无正式 A 板联调射频时使用。 |
| `OBJ/` | Keil 构建产物与主机测试输出目录（不入库）。 |

新增文件前先检查同一工程是否已有对应模块。已有模块时优先在原目录维护。同一模块的 `.c` 和 `.h` 放在一起。
