# tars-io-mux v0_1a — ADG1408 双极性精密模拟 mux

相对 **v0_1**（CD74HC4067，16 路，0…VCC）的硬件变体：把开关芯换成 **ADG1408**，做成可挂 TNB 的 **8:1 双极性精密模拟多路复用节点**。

## 定位

| | v0_1 | v0_1a |
|--|------|-------|
| 开关 | CD74HC4067SM | ADG1408YRUZ |
| 通道 | 16 | 8（S1…S8 ↔ I0…I7） |
| 信号域 | 0…VCC（逻辑电源） | ±12 V（J9） |
| COM | J3 同轴 | J3 同轴（同） |
| 通道引出 | J4 | J4 的 I0…I7（I8…I15 不用） |
| PRODUCT_ID | `0x0001` | `0x0002` (`TNB_PRODUCT_IO_MUX_HV`) |
| 能力名 | `mux16` | `mux8_hv` |
| EN 极性 | ~E **低有效** | EN **高有效** |

数字骨干（STM32F030K6、I²C/TNB、ADC、PWM、ALERT/SWD）与 v0_1 相同。

## 原理图 / 工程

命名约定：

| 文件 | 含义 |
|------|------|
| `tars-io-mux.kicad_pro` | 原始工程 |
| `tars-io-mux.a.kicad_pro` | 变体 `.a`（ADG1408）；**工程名不含版本号** |
| `tars-io-mux.v0_1.kicad_sch` / `.kicad_pcb` | 原工程下的设计版本 |
| `tars-io-mux.v0_1a.kicad_sch` | 变体 `.a` 下的设计版本（版本号带 `a`） |

```
pcb/tars-io-mux.a.kicad_pro       ← 打开此变体工程
pcb/tars-io-mux.v0_1a.kicad_sch   ← 当前设计版本文档
pcb/tools/make_v0_1a.py           ← 从 v0_1 再生（勿对整文件做 sexp 往返）
```

再生：

```bash
cd pcb && python3 tools/make_v0_1a.py
```

**PCB**：v0_1a 尚未布线；封装与供电相对 v0_1 有变（TSSOP-16 + ±12 V），需新 layout。

## 数字域供电（全 5V）

I²C 口兼作数字供电；**无 3.3V LDO**。ATtiny13A 与逻辑直跑 5V。

| 网名 | 含义 |
|------|------|
| `VIN_5V` | J1/J2 针脚 2，总线 5V 入口（菊花链直通） |
| `+5V` | 板内数字轨：经 F1(PTC 0.5A) → D2(SS14) 后供给 MCU / 上拉 / LED / ESD |

J1/J2 针序：**1=GND，2=VIN_5V，3=SDA，4=SCL**。

保护与去耦（见原理图左上「DIGITAL 5V POWER + I2C PROTECTION」）：

- `F1` PTC、`D2` 串联肖特基（反接/倒灌）、`D3` SMBJ5.0A TVS
- `C1` 10µF + `C2` 100nF on `+5V`；`C8` 1µF 靠近 MCU
- `D4` PRTR5V0U2X：SDA/SCL 轨到轨 ESD（接 `+5V`/GND）
- `R5`/`R6` 10k 上拉到 `+5V`：整条总线只焊一组（多节点时只焊一块板；其余 DNP）。若改由 master 侧提供，须用**外部电阻上拉到 5V**，禁止 MCU 内部上拉（见 `tars-node-bus.md` §0）

ADG1408 模拟轨仍为 J9 的 ±12V（`C20`/`C21` 100nF + `C22`/`C23` 1µF）；A0/A1/A2/EN 经 `R10`–`R13` 33Ω。

再生/补丁脚本：`pcb/tools/apply_5v_digital_power.py`（已应用到 `tars-io-mux.a.kicad_sch`）。
新增器件一律用**网络标签**互联，不画线。

## 与 tars-active-rescap

适合外挂作 Howland **Rset 量程开关**或其它 ±Vs 模拟路由：

- COM / I0…I7 接应用侧电阻网络或信号
- I²C 接 TARS master，写 `MUX_CH` 0…7、`MUX_EN`

不要把 ADG1408 的 ±Vs 脚接到 3V3。

## 固件

**注意**：KiCad 工程 `tars-io-mux.a` 当前量产 MCU 为 **ATtiny13A**（见 `firmware/attiny13a/`），
与下文「仍用 F030 驱动 ADG1408」的可选 CMake 变体不是同一条产品线。

### ATtiny13A（PCB `.a`，推荐）

```bash
cd firmware/attiny13a && make
./scripts/flash.sh build/tars-io-mux-attiny13a.hex --board-id 0
```

需 ISP + `avrdude`（**不是** DAP-Link）。见该目录 README。

### STM32F030 + ADG1408（可选软件变体）

```bash
cmake -S firmware/stm32f030 -B firmware/stm32f030/build/v01a -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBOARD_ID=0 -DIOMUX_HW_V01A=ON
cmake --build firmware/stm32f030/build/v01a
```

默认（不设 `IOMUX_HW_V01A`）仍为 v0_1 / 4067。

## 控制映射

| 功能 | MCU | ADG1408 |
|------|-----|---------|
| A0 | PB4 | A0 |
| A1 | PB3 | A1 |
| A2 | PA5 | A2 |
| EN | PB5 | EN（高=导通） |
| — | PA4 | 未用（固件拉低） |
