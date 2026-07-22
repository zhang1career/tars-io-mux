# tars-io-mux — ATtiny13A 从机（PCB `.a`）

ADG1408 8:1 双极性 mux，TNB **PROFILE_LITE**，静态 I²C 地址（EEPROM `board_id`）。

## 与 DAP-Link 的关系

| 用途 | 工具 |
|------|------|
| STM32F030（本仓另一目标） | 你现有的 **DAP-Link / CMSIS-DAP**（SWD）即可 |
| **ATtiny13A（本目录）** | **不能**用 DAP-Link。需要 **ISP** 下载器 + **avrdude** |

ATtiny13A 编程口是 SPI 式 ISP（MOSI/MISO/SCK/RESET），不是 SWD。

### 需要安装的软件

```bash
brew install avr-gcc avr-binutils avr-libc avrdude
```

另备硬件之一：USBasp、Arduino 作 ISP、Atmel-ICE（ISP 线序）、或其它 avrdude 支持的 programmer。

## 引脚

默认映射见 `board_pins.h`（Makefile `-include`，可 `-DSOFT_I2C_*` 覆盖）：

| 脚 | 功能 | ISP 复用 |
|----|------|----------|
| PB0 | I2C_SDA | MOSI |
| PB1 | I2C_SCL | MISO |
| PB2 | MUX_A0 | SCK |
| PB3 | MUX_A1 | — |
| PB4 | MUX_A2 | — |
| PB5 | ~RESET | RESET（**不作 GPIO**） |

`MUX_EN`（ADG1408 EN，**高有效**）由硬件上拉/常使能；固件读 `MUX_EN` 恒为 1，写忽略。  
请在原理图确认 EN 已接到 VDD 或已上拉的 RESET 网；若 EN 悬空则不能保证常使能。

PB0/PB1 若改作 AIN，须把 I²C 挪到其它脚并减少 mux 选择线（保留 RESET 时仅 5 个 GPIO）。

## 构建

```bash
cd firmware/attiny13a
make
make size    # Flash 务必 < 1024
# 可选：make CFLAGS_EXTRA='-DSOFT_I2C_SDA_BIT=3 -DSOFT_I2C_SCL_BIT=4'
```

## 烧录

```bash
./scripts/flash.sh build/tars-io-mux-attiny13a.hex --board-id 3
# 可选：--uid aabbccddeeff001122334455
# 可选：--ron-mohm 4120,4205,4188,4150,4220,4190,4175,4210
# 可选：--programmer usbasp   # 或 avrisp / atmelice_isp 等
```

EEPROM 布局：`[0]=board_id`，`[1..12]=uid[12]`，`[13..28]=ron_mohm[8]`（LE `i16`，单位 mΩ）。  
未传 `--uid` 时随机生成 12 字节；未传 `--ron-mohm` 时标定区保持 `0xFF`（未标定）。  
每次烧录会重写整块 EEPROM，需保留标定/UID 时请显式传入。

推荐 fuse（脚本默认 `lfuse=0x7A`）：内部 9.6 MHz **÷8 → 约 1.2 MHz**、保留 RESET。
`CKDIV8` 一旦烧成 0，普通 USBasp/ISP **无法再改回满速**（需 HVSP 才能写 `0xFA`）。
在 1.2 MHz 下 soft-I²C 请把主机 Node Bus 降到约 **10 kHz**（见 TARS `I2C2`）。

## 协议行为（lite）

- `PROFILE=0x01`（LITE），不响应 ARP `0x61`
- 能力：1 条 `mux8`（通道 0..7）
- 健康：READY / HEARTBEAT / LAST_ERR / I2C_OK（`UPTIME`/温度/VDDA 读为 0）
- `UID` / `MUX_LOSS`：**I²C 不暴露**（Flash 预算）；`flash.sh` 仍可写入 EEPROM 供后续/主机侧标定
- 无 ALERT

标定流程与 EEPROM 布局见 `docs/mux-channel-cal.md`。
