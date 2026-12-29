# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概览

课程设计「仓库环境监测与安防报警系统」：两块战舰V4（STM32F103ZET6）通过 NRF24L01 组网。

- **BoardA（现场节点）**：DHT11 / MQ-2 / 火焰 / PIR 采集 + RGB / 继电器本地报警闭环，NRF 与 B 板组帧通信。
- **BoardB（监控网关）**：OLED 显示 / ESP8266 上云 / RC522 刷卡，NRF 与 A 板组帧通信。

寄存器版工程（非 HAL，`uAC6=0` AC5），继承父目录 `D:\STM32课设` 的官方例程工具链约定——Keil/OpenOCD 路径、初始化顺序、启动文件差异、`.uvprojx` 注册规则、编码规范等都在 `D:\STM32课设\CLAUDE.md`，此处不重复。

## 构建

两板是两条独立工程，各自编译，产物在各自 `Output/atk_f103.hex`：

```powershell
& "D:\Keil_v5\UV4\UV4.exe" -b "D:\STM32课设\Warehouse-Environment-Monitoring-and-Security-Alarm-System\BoardA\Projects\MDK-ARM\atk_f103.uvprojx" -o "$env:TEMP\buildA.log"
& "D:\Keil_v5\UV4\UV4.exe" -b "D:\STM32课设\Warehouse-Environment-Monitoring-and-Security-Alarm-System\BoardB\Projects\MDK-ARM\atk_f103.uvprojx" -o "$env:TEMP\buildB.log"
```

## 架构

- BoardA/BoardB 是两份**互相独立的自包含工程**，各自带完整 `Drivers/BSP`、`Drivers/SYSTEM`、`Drivers/CMSIS`；改一处不会影响另一块板。`User/` 下的 `main.c`、`board_init.c`、`scheduler.c` 是自建业务代码，其余 BSP 是从官方例程拷来的驱动。
- 主循环极简：`main()` 只调 `board_init()`，然后 `while(1) sched_run()`。
- **scheduler**：协作式任务调度器。TIM6 每 1ms 触发 `sched_tick_isr()` 累加 tick，`sched_run()` 在主循环按 `period_ms` 到期调用任务。任务函数必须**短小、非阻塞**，用 `sched_add()` 注册（`User/scheduler.h` 定义了 `sched_task_t`）。
- **引脚集中管理**：所有引脚宏在 `Config/pin_config.h`（文件头有注释对照表），改引脚只改这里。
- **NRF 协议**：`Middlewares/NRF_PROTOCOL/nrf_protocol.h` 定义固定 32 字节帧 `[0]=0xAA [1]=0x55 [2]=类型 [3]=序号 [4..27]=数据区 [28..30]=保留 [31]=校验和`；类型 `DATA(0x01, A→B)` / `CTRL(0x02, B→A)` / `ACK(0x03)`。

## 关键硬件复用

- 两板 NRF24L01 均挂 **SPI2**（PB13 SCK / PB14 MISO / PB15 MOSI），CE=PG8、CSN=PG7、IRQ=PG6。
- **BoardA**：SPI2 在 NRF24L01 与 25Q128(NORFLASH) 之间复用，靠 CS 分时。
- **BoardB**：SPI2 在 NRF24L01 与 RC522 之间复用（RC522 CS=PB0、RST=PB1）。OLED 是**并行 8080 接口**（P6 座：PC0~PC7 数据 + PD3 RS / PD6 CS / PG15 RST / PG14 WR / PG13 RD），非 I2C/SPI。ESP8266 走 USART1（PA9/PA10，P4 跳线须拔掉以断开 CH340）。

## 当前进度（脚手架阶段）

- `nrf_protocol.c` 是**空实现**（只有帧格式注释），打包/解包/校验尚未写。
- 各板 `board_init.c` 目前只挂了 `demo_led_toggle`（500ms 翻转 LED0）验证调度器 tick；A 板的 DHT11/MQ2/火焰/PIR/RGB/继电器，B 板的 OLED 显示/ESP8266 上云/RC522 的实际采集与控制逻辑还没写。
- BSP 目录已拷好但未全部编译进工程：A 板 `MQ2/FLAME/PIR/RGB/RELAY`、B 板 `ESP8266/RC522` 均未在 `.uvprojx` 注册。新增 `.c` 需在对应 Group 里注册（见父目录 CLAUDE.md）。
