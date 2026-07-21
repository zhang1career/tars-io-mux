# platforms/attiny13a — 可复用 ATtiny13A 模板

给资源极紧的 TNB **lite** 从机用（1KB Flash / 64B SRAM / 64B EEPROM）。

## 内容

| 文件 | 职责 |
|------|------|
| `soft_i2c_slave.c/.h` | 软件 I²C 从机（无硬件 TWI/USI） |
| `tnb_slave_lite.c/.h` | 精简寄存器引擎（身份 / 健康最小集 / MUX / 单条能力 / `MUX_LOSS` RO） |

板级工程只需提供：

- `board_mux_set(ch)` / `board_id_get()` / `board_uid_read(out[12])`
- 调用 `TnbLite_Init(addr)` + `SoftI2c_Init()`，主循环里 `TnbLite_Tick()`

本仓库示例板：`firmware/attiny13a/`（tars-io-mux PCB `.a`）。

## 工具链（与 DAP-Link 无关）

ATtiny13A **不能**用 CMSIS-DAP / DAP-Link（那是 ARM SWD）。需要：

```bash
brew install avr-gcc avr-binutils avr-libc avrdude
```

另备 **ISP 下载器**（USBasp / Arduino-as-ISP / Atmel-ICE 的 ISP 口等），接 MOSI/MISO/SCK/RESET/VCC/GND。
