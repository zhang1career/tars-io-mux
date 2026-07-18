# tars-io-mux 固件

```
firmware/
├── stm32f030/     # PCB v0_1（及可选 F030+ADG1408 变体）— SWD / DAP-Link
├── attiny13a/     # PCB .a（ATtiny13A + ADG1408）— ISP / avrdude
shared/tnb/        # TNB 协议真源（两目标 + tars 主控共用）
platforms/attiny13a/  # 可复用的 tiny13 soft-I2C + TNB lite 模板
```

| 目标 | MCU | 下载 | 说明 |
|------|-----|------|------|
| `stm32f030/` | STM32F030K6 | **DAP-Link（SWD）** | PROFILE_FULL，可 ARP |
| `attiny13a/` | ATtiny13A | **ISP + avrdude**（不是 DAP-Link） | PROFILE_LITE，EEPROM 地址 |

协议见 [`../docs/tars-node-bus.md`](../docs/tars-node-bus.md)。
