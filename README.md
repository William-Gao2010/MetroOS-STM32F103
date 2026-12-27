# MetroOS for STM32F103 (ATK Elite V2)

一套基于 **STM32F103ZET6（正点原子 精英 V2 开发板）** 的 **微软 Metro 风格触屏手机系统 + 传感器检测平台 + PC 端上位机工作台**，全程支持纯命令行编译与串口 ISP 烧录，同时兼容 STM32CubeIDE。

## 核心特性

### 1. MCU 端 MetroOS v2.1（72MHz + 4.3 寸 ILI9806G 480×800 电容触摸屏）
- **自定义应用包格式 `.mapp`（Metro App Package）**：标准包头魔数 `0x4D415050`（`MAPP`）、版本校验与生命周期回调（详见 [mapp_sdk/MAPP_SPEC.md](mapp_sdk/MAPP_SPEC.md)）。
- **原生 16×16 中文 + 8×16 Consolas 点阵渲染**：1:1 锐利字体，无放大颗粒感。
- **Metro 交互与动效**：开机 4 色微软田字格徽标 + 奔跑加载点动画、底部 `[ 开始 ]` 弹出式 2×4 开始菜单抽屉、水平扫屏转场、右滑返回主页、触控按键音效。
- **内置 8 款 `.mapp` 现代应用**：
  - `sysmon.mapp` — 系统监视器（CPU 72MHz、实时滚动负载图、Flash/SRAM 占用、活跃进程）
  - `sensors.mapp` — 传感器中心（光敏 `PF8/ADC3_IN6`、MCU 内部温度 `ADC1_IN16`、供电 `VDDA`）
  - `wave.mapp` — 实时双曲线示波器与极值统计
  - `alarm.mapp` — 电子时钟与闹钟（支持上位机自动对时、到点蜂鸣器间歇响铃、`KEY0` 一键静音）
  - `calc.mapp` — 4×4 Metro 触控计算器
  - `files.mapp` — 文件管理器（支持点击 `.mapp` 直接启动应用）
  - `settings.mapp` — 系统设置（`LED1`、`LED0`、触控音效、采样刷新率、时钟校准）
  - `paint.mapp` — 5 色手指触控画板

### 2. PC 端上位机（MetroOS Studio v2.0）
- 统一微软 Metro 暗色扁平化界面（[gui/sensor_gui.py](gui/sensor_gui.py)）。
- 自动检测并连接串口，连接后**自动同步电脑精确时间**到开发板。
- 实时示波器、远程切换开发板 `.mapp` 应用、一键命令行编译烧录（`F5`）、一键调用 STM32CubeIDE、自动记录 Markdown 格式实验日志（支持手动插入备注）。

### 3. 纯命令行工具链
- [tools/build_and_flash.ps1](tools/build_and_flash.ps1)：调用 `arm-none-eabi-gcc` + `make` 一键编译并烧录。
- [tools/stm32_flasher.py](tools/stm32_flasher.py)：纯 Python 实现的 STM32 USART Bootloader（AN3155）烧录器，支持正点原子 CH340G 一键下载电路。
- [tools/gen_font.py](tools/gen_font.py)：基于 Windows GDI 离线生成 16×16 中文与 8×16 ASCII 原生点阵字库。

## 快速开始

```powershell
# 一键编译并烧录固件（将 COM8 替换为你的实际串口）
powershell -ExecutionPolicy Bypass -File .\tools\build_and_flash.ps1 -Port COM8

# 启动 PC 端 MetroOS Studio 上位机
powershell -ExecutionPolicy Bypass -File .\start_gui.ps1
```
