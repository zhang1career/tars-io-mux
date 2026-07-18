# tars-io-mux 从机固件（STM32F030K6）

本固件把 `tars-io-mux` **STM32F030** 板做成 TNB `PROFILE_FULL` I²C 从机。
协议：[`../../docs/tars-node-bus.md`](../../docs/tars-node-bus.md)（真源在 `shared/tnb/`）。
ATtiny13A 目标见旁路 [`../attiny13a/`](../attiny13a/)。

## 目录结构

```
firmware/stm32f030/
├── App/                    # 应用层（业务，手写）
│   ├── iomux_board.h/.c     # 板级抽象：mux / ADC / PWM / ALERT
│   ├── iomux_caps.h/.c      # 能力描述表 + UDID 构造
│   ├── iomux_node.h/.c      # 协议引擎：寄存器读写 + ARP + 健康
│   └── iomux_i2c.c          # I2C 从机传输 glue
├── Core/ …                 # main / 时钟 / 外设 init
├── CMakeLists.txt          # 已链接 ../../shared/tnb
└── README.md
```

`Drivers/`（HAL + CMSIS）、`startup_stm32f030x6.s` 与 `STM32F030X6.ld` 已从 STM32CubeF0 裁剪入库；`Core/` 为手写板级 init（与下表引脚一致）。

## 引脚 / 外设（对照 CubeMX）

若用 CubeMX 重生工程，选 STM32F030K6Tx、工具链 **CMake**，按下表配置后保留本仓库 `App/` 与 `Core/` 业务文件：

| 外设 | 引脚 | 配置 |
|------|------|------|
| I2C1 | PB6=SCL, PB7=SDA | I2C，100kHz；开启中断 `I2C1 global interrupt` |
| ADC  | PA0,PA1,PA2,PA3 | IN0..IN3 单端；开启内部 Temperature Sensor + VREFINT |
| TIM1 | PA8,PA9,PA10,PA11 | CH1..CH4 PWM Generation |
| MUX 控制 | PB4,PB3,PA5,PA4,PB5 | GPIO_Output（App 里初始化，可不在 CubeMX 配） |
| ALERT | PA15 | GPIO_Output（App 里配为开漏，CubeMX 可留默认） |
| SWD | PA13,PA14 | Serial Wire |
| HSE | PF0,PF1 | Crystal 8MHz |
| 时钟 | — | HSE→PLL×6=48MHz；I2C1 时钟源=SYSCLK |

> 注意：CubeMX 生成的 `MX_*_Init`/MSP/IT 与本仓库 `Core/Src` 内的同名文件功能一致，
> 可直接用本仓库版本，或让 CubeMX 生成后把 App/ 的 4 个回调（`HAL_I2C_AddrCallback`
> 等，在 `iomux_i2c.c`）保留即可。

## 板载 ID 与地址

- 每块板一个 **板载 ID**（0..31），编译期通过 CMake 缓存变量传入：
  ```
  cmake --preset Release -DBOARD_ID=3
  ```
  或在烧录不同板时用不同 `BOARD_ID`。
- 首选 I²C 从地址 = `0x10 + BOARD_ID`。
- 若两块板 ID 冲突，master 用 UID 仲裁（ARP，地址 0x61）动态重分配运行地址，
  见协议 §5。要改成读硬件跳线，只需覆盖 `iomux_board.c` 里的弱函数
  `IomuxBoard_BoardId()`。

## 构建 / 烧录

```
# 本机若 PATH 无 cmake，可用 CMake.app：
#   export CMAKE_BIN=/Applications/CMake.app/Contents/bin/cmake
cmake -S firmware/stm32f030 -B firmware/stm32f030/build/Release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBOARD_ID=0
cmake --build firmware/stm32f030/build/Release

# DAP-Link / CMSIS-DAP（SWD J6）一键编译+烧录：
./firmware/stm32f030/flash.sh
# BOARD_ID=3 ./firmware/stm32f030/flash.sh
```

产物：`build/Release/tars-io-mux.elf/.bin/.hex`。OpenOCD 配置见同目录 `openocd.cfg`。

### 硬件变体 v0_1a（ADG1408）

```
cmake -S . -B build/v01a -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBOARD_ID=0 -DIOMUX_HW_V01A=ON
cmake --build build/v01a
```

详见 [`../docs/tars-io-mux-v0_1a.md`](../docs/tars-io-mux-v0_1a.md)。

## 与 TARS 主控对接

主控侧驱动见 tars 仓库 `App/node_bus/`（`TarsNodeBus_*`）。接线：

- **I²C**：io-mux 的 J1(I2C_IN) 的 SDA/SCL/GND/VCC 接到主控 I²C；多块板用 J1→J2 菊花链。
- **ALERT**：J8/PA15 固件配为**开漏、低有效**（不是 Cortex EVENTOUT 功能，只借用该引脚）。
  多块板的 ALERT 直接**并到主控同一根 EXTI 输入**（wire-OR），故障任一拉低即触发。
  - 上拉**只在主控端**放一颗（~4.7k–10k 或用内部上拉），从机端不带上拉。
  - 主控（STM32F429）接收脚推荐 **PD4/PD5/PD7**（EXTI 可用、板上已引出、非 SDRAM 占用），
    配置为输入 + 上拉 + 下降沿中断；最终选脚建议与所选 I²C 走同一排线。
  - 切勿把 ALERT 配成推挽或启用真 EVENTOUT(SEV) 复用功能——会导致多板短路且无法维持电平。

详见 [`../docs/tars-node-bus.md`](../docs/tars-node-bus.md) §7。
