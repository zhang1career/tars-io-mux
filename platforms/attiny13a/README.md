# platforms/attiny13a — 可复用 ATtiny13A 模板

TNB **PROFILE_LITE** 参考实现（ATtiny13A：1KB Flash / 64B SRAM / 64B EEPROM）。
传输约束由协议常量决定（写 payload≤1、STOP+gap 读、无 Sr）；见 `docs/tars-node-bus.md` §2。

## 内容

| 文件 | 职责 |
|------|------|
| `soft_i2c_slave.c/.h` | 软件 I²C 从机（无硬件 TWI/USI），PORTB |
| `tnb_slave_lite.c/.h` | 精简寄存器：身份 / HEARTBEAT·LAST_ERR·I2C_OK / MUX / 单条 CAP |

板级工程（示例 `firmware/attiny13a/`）需提供：

- `Board_MuxSet` / `Board_GetBoardId` / `Board_ReadUid`（可 stub）等（见 `tnb_slave_lite.h`）
- `TnbLite_Init()` + `SoftI2c_Init(addr, …)`，主循环 `SoftI2c_Poll()` + 可选 `TnbLite_Tick1s()`
- 引脚：`-include board_pins.h` 或 `-DSOFT_I2C_SDA_BIT` / `SOFT_I2C_SCL_BIT`（勿仅在 include 前 `#define`）

`MUX_LOSS` / UID / 0x2D–0x2F：**I²C 不实现**（保留读 0）；xfer 能力只看 `PROFILE_LITE`。

## 工具链（与 DAP-Link 无关）

ATtiny13A **不能**用 CMSIS-DAP / DAP-Link（那是 ARM SWD）。需要：

```bash
brew install avr-gcc avr-binutils avr-libc avrdude
```

另备 **ISP 下载器**（USBasp / Arduino-as-ISP / Atmel-ICE 的 ISP 口等），接 MOSI/MISO/SCK/RESET/VCC/GND。
