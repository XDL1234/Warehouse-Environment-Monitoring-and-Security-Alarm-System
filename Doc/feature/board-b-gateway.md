# B 板网关固件合入与目录架构更新

## WHY

仓库原有的 `BoardB/` 目录仅保留初始的 OLED 基础模板工程，尚未合入实际的 B 板门口网关固件。需要将完整的 `BoardB_Gateway` 工程替换到 `BoardB/` 下与 `BoardA/` 同仓维护，并按 B 板实际采用的标准外设库工程布局更新仓库固件文件存放规则。

## WHAT

- 以完整的 B 板门口网关工程（STM32F103ZET6，标准外设库 3.5.0，Keil 工程 `BoardB/USER/BoardB_Gateway.uvprojx`）替换 `BoardB/` 原有占位模板文件：
  - **双向无线与下行控制**：`PROTOCOL/` 与 `HARDWARE/nrf24l01.c` 实现 32 字节定长无线帧接收、3 ms 窗口回复 `0x02`/`0x03`、命令重发（最多 3 次）、`last_cmd_ack` 核对及 3 秒超时离线告警；内置 `SIM ON/OFF` 本地闭环模拟模式。
  - **双屏显示与按键交互**：支持 4.3 寸 NT35510 TFT-LCD（脏区增量刷新）与 0.96 寸 I2C OLED 同步三页中文显示，板载按键支持翻页、消音／请求消警、强制布撤防、演练触发和 2 秒长按开启录卡窗口。
  - **RFID 巡更与 TF 卡日志**：`HARDWARE/rc522_spi.c` 支持 4 字节 UID 白名单核验与现场录卡，布防态刷合法卡下发 30 秒闯入临时豁免；`FATFS/` 与 `HARDWARE/sd_disk.c` 将事件追加写入 `PATROL.CSV`，无卡或写失败时自动降级至 16 条 RAM 环形缓存并在恢复挂载后补写。
  - **云端上报与视觉串口扩展**：`APP/esp_aliyun.c` 与 `APP/cloud_control.c` 通过 USART3 驱动 ESP8266，支持巴法云（`whstate`/`whcmd`/`whack`，含短指令及回读核验）和阿里云 MQTT 接入，默认 `BoardB/USER/esp_config.h` 保持空凭据；`APP/ai_vision.c` 通过 USART2 解析 `$AI,...` 视觉事件。
  - **配套联调工具与文档**：随工程提供浏览器 Web Serial 面板 [B板联调台.html](../../BoardB/B板联调台.html)、[使用说明](../../BoardB/README.md)、[验证记录](../../BoardB/DOC/验证记录.md) 以及主机回归测试与构建校验脚本。
- 更新 [固件文件存放规则](../agent/architecture.md)，将 `BoardA/` 与 `BoardB/` 的目录职责分开列出，明确 `BoardB/` 下 `USER/`、`APP/`、`HARDWARE/`、`PROTOCOL/`、`SYSTEM/`、`CORE/`、`STM32F10x_FWLib/`、`FATFS/`、`DOC/`、`TEST/`、`TOOLS/`、`A_DEMO/` 及 `OBJ/` 的存放规范。

## TEST

- **Keil MDK 构建与 HEX 校验**：在 `BoardB/` 下执行 `powershell -ExecutionPolicy Bypass -File BoardB/TOOLS/rebuild.ps1`（ARMCC V5.06 update 7 build 960）：
  - `BoardB/USER/BoardB_Gateway.uvprojx`：`0 Error(s), 0 Warning(s)`（`Code=38812 RO-data=71652 RW-data=292 ZI-data=35740`）。
  - `BoardB/A_DEMO/NodeA_RadioTest.uvprojx`：`0 Error(s), 0 Warning(s)`（`Code=6418 RO-data=402 RW-data=76 ZI-data=18068`）。
  - `BoardB/TOOLS/verify_hex.py` 校验 `BoardB_Gateway.hex`（110,756 字节）与 `NodeA_RadioTest.hex`（6,896 字节）记录校验和、Flash 地址范围及栈顶／复位／`TIM4`／`USART1..3` 中断向量全部通过。
- **主机 GCC 回归测试**：执行 `powershell -ExecutionPolicy Bypass -File BoardB/TEST/run.ps1`（`gcc -std=c99 -Wall -Wextra -Werror`），共 16 组 1,789 项检查全部通过（`ALL PASSED: 16 groups, 1789 checks`）。
- **实板联调待办**：双板正式固件无线空口往返、TF 卡实物挂载及双屏整机联调待按 [A 板无线对接交付报告](board-a-board-b-handoff.md) 与 [B 板验证记录](../../BoardB/DOC/验证记录.md) 现场合验。
