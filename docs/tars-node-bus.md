# TARS Node Bus (TNB) — I²C 下位机通用协议 v1

TARS Node Bus 是 TARS 主控（master，STM32F429）与挂在同一条 I²C 总线上的一个或多个
下位机节点（slave，如本项目 `tars-io-mux` 的 STM32F030K6）之间的通用通信协议。

设计目标：

1. **发现（Discovery）** —— master 无需硬编码即可发现总线上的节点，节点自描述其身份。
2. **能力上报（Capability）** —— 节点用 TLV 描述它有哪些可控/可读资源，以及“怎么操作”
   （寄存器地址、范围、单位）。master 读一次就能建立设备模型。
3. **健康状态（Health）** —— 节点提供统一的状态位、故障标志与遥测。
4. **控制（Control）** —— master 用寄存器读写或帧化命令控制节点资源。
5. **多节点 + 即插即用** —— 板载 ID 映射首选地址；ID 冲突时用 MCU 96 位 UID 做
   SMBus-ARP 式仲裁枚举，master 动态分配运行地址。
6. **告警（Alert）** —— 节点用一根开漏、低有效、可 wire-OR 的 ALERT 线（io-mux 复用
   EVENTOUT/PA15）向 master 发中断，master 再轮询定位。

协议本身与具体是哪条 I²C 总线、master 用哪组引脚**无关**。

---

## 0. 物理层 / 电气（I²C）

TARS Node Bus 的 I²C 电气约定（与协议帧无关；master / slave / 线缆均须遵守）：

| 项 | 约定 |
|----|------|
| 总线 VIO | **5 V**（与从机数字轨一致；非 3.3 V） |
| 驱动 | SDA / SCL 一律 **开漏**（禁止推挽） |
| 上拉 | **只许外部电阻**上拉到总线 VIO；整条总线 **只保留一组** |
| MCU 内部上拉 | **禁止**（master 如 STM32F429 配置 `GPIO_MODE_AF_OD` + `GPIO_NOPULL`） |
| 典型阻值 | **10 kΩ**（与 100 kHz 标准模式匹配；多节点电容升高时可酌减，仍须外阻） |
| 上拉安置 | 优先焊在 **一块** 从机板（io-mux：`R5`/`R6`→`+5V`）；其余节点 DNP。若从机均不焊，则在 master 侧转接板/线缆放外阻上拉到 **5 V**，**不得**改用 MCU 内部上拉 |

原因：master GPIO 内部上拉拉到 3.3 V VDD；与 5 V 外拉并存会分压，高电平不合格。本总线以 5 V 供电与 5 V 逻辑电平为设计前提。

> **范围**：本节约定仅约束 **Node Bus 外挂 I²C**（如 I2C2 PB10/PB11）。DISC1 板载外设总线（如 I2C3 触摸）不在此列。  
> **ALERT** 线规则见 §7：可在 master 端上拉（含内部上拉），**不要**套用到 SDA/SCL。

---

## 1. 术语与常量

| 名称 | 值 | 说明 |
|------|----|------|
| `TNB_PROTO_VER` | `0x01` | 协议版本 |
| `TNB_VENDOR_TARS` | `0x5441` | 厂商 ID（ASCII "TA"） |
| `TNB_PRODUCT_IO_MUX` | `0x0001` | 产品 ID：io-mux v0_1（CD74HC4067，16ch） |
| `TNB_PRODUCT_IO_MUX_HV` | `0x0002` | 产品 ID：io-mux v0_1a（ADG1408，8ch 双极性） |
| I²C 速率 | 100 kHz（标准模式） | 与 §0 外部 10 kΩ 上拉匹配，兼容级联 |
| 地址位宽 | 7-bit | |

### 1.1 地址规划（7-bit）

| 用途 | 地址 | 说明 |
|------|------|------|
| 广播/复位（General Call） | `0x00` | 总线级复位、进入枚举 |
| ARP 枚举地址 | `0x61` | 所有“未解析”节点在此地址应答，用于发现与仲裁分配 |
| 告警响应地址 (ARA) | `0x0C` | 可选：master 在此地址读一字节，得到当前告警节点的地址 |
| 运行地址池 | `0x10 … 0x2F` | 最多 32 个节点；`首选地址 = 0x10 + board_id`（`board_id` 0..31） |

`0x61`/`0x0C` 沿用 SMBus ARP / ARA 惯例；运行地址池避开 I²C 保留区（`0x00-0x07`、`0x78-0x7F`）。

### 1.2 双地址从机

每个节点在 I²C 硬件上**同时**响应两个地址（STM32 I²C 的 OwnAddress1 + OwnAddress2）：

- **主地址（primary）**：上电时等于首选地址 `0x10 + board_id`；被 master 通过 ARP 重新分配后变为分配值。
- **ARP 地址（0x61）**：只要节点尚未被“确认解析”（AR=0），就一直在此应答，供 master 枚举与仲裁。

这样：ID 全局唯一时零枚举即可用首选地址直接通信；一旦 ID 冲突，master 通过 ARP 逐个重分配。

---

## 2. 传输层：寄存器访问

节点暴露一个 **8 位寄存器指针空间**。帧格式统一；**传输约束唯一由 `PROFILE` 决定**（见下表与 `tnb_protocol.h` 中 `TNB_MAX_*` / `TNB_XFER_FLAGS_*`），不写入每帧，也不依赖从机再报一遍。

| PROFILE | 定位 | max write payload | max read burst | 标志（`TNB_XFER_*`） |
|---------|------|-------------------|----------------|----------------------|
| `LITE`（`0x01`） | **低性能从机规范档**（ATtiny13A / soft-I²C 等） | **1**（`[reg‖1 data]`） | **16** | `NO_SR` \| `STOP_FLUSH_WRITE` \| `STATIC_ADDR_ONLY` \| `BYTE_READ_PREF` |
| `FULL`（`0x00`） | 硬件 I²C 完整节点（如 F030） | **16** | **32** | `STOP_FLUSH_WRITE` |

**Master 规则（规范，非建议）：**

1. 读到 `PROFILE` 后，必须套用上表对应常量；不得再向 LITE 询问 0x2D–0x2F。
2. 身份未知时：按 **LITE** 约束访问（保守，兼容低性能从机）。
3. `PROFILE_LITE`：**永不**实现、也**永不**要求 0x2D–0x2F（读为 0 / 保留）；传输能力以本表为准，一锤定音。
4. `PROFILE_FULL`：必须在 0x2D–0x2F 镜像上表 FULL 常量（供调试/自省）；master 仍以 PROFILE 表为准，寄存器值不得放宽表内上限。

### 2.1 写寄存器
```
S | ADDR+W | reg_ptr | data0 | data1 | ... | [PEC] | P
```
写入后寄存器指针自增。payload 长度不得超过该节点 PROFILE 的 max write payload（LITE 即为 1）。

### 2.2 读寄存器

**FULL**（允许 Sr）示意：
```
S | ADDR+W | reg_ptr | Sr | ADDR+R | data0 | data1 | ... | [PEC] | (N)P
```

**LITE**（强制，因 `NO_SR`）：
```
S | ADDR+W | reg_ptr | P
  … master 短延迟（STOP_FLUSH）…
S | ADDR+R | data0 | … | (N)P
```
单次读长度不得超过 max read burst；更长由 master 按寄存器指针分段。身份窗口宜逐字节读（`BYTE_READ_PREF`）。

### 2.3 PEC（Packet Error Check，可选）

CRC-8，多项式 `0x07`，初值 `0x00`（即 SMBus PEC），覆盖**从第一个地址字节到最后一个数据字节的所有字节**（包含 `ADDR+W`、`reg_ptr`、`Sr`、`ADDR+R`、data）。

- master 可选择是否附带 PEC。
- 节点若在写事务末尾收到多出的一个字节，则将其当作 PEC 校验；校验失败则丢弃本次写、置 `LAST_ERR = TNB_ERR_CRC`、不改变寄存器。
- 读事务中，节点在数据后再多发一个 PEC 字节；master 可读可不读。

---

## 3. 寄存器映射

`R` = 只读，`W` = 只写，`RW` = 读写。多字节均为**小端**。

### 3.1 身份 / 信息区（0x00–0x1F，RO）

| 偏移 | 名称 | 类型 | 说明 |
|------|------|------|------|
| 0x00 | `PROTO_VER` | u8 | 协议版本 = `TNB_PROTO_VER` |
| 0x01 | `STATUS` | u8 | 见 §3.2 状态位 |
| 0x02 | `VENDOR_ID` | u16 | 厂商 ID |
| 0x04 | `PRODUCT_ID` | u16 | 产品 ID |
| 0x06 | `FW_VER` | u16 | 固件版本 `(major<<8)|minor` |
| 0x08 | `BOARD_ID` | u8 | 板载 ID（烧录/焊接定义，0..31） |
| 0x09 | `ADDR` | u8 | 当前主地址（7-bit） |
| 0x0A | `CAP_COUNT` | u8 | 能力描述符数量 |
| 0x0B | `PROFILE` | u8 | `0x00=FULL`，`0x01=LITE`。**同时选定 §2 传输约束**（见上表） |
| 0x0C | `UID` | u8[12] | 96 位 UID：FULL 为芯片 UID；LITE 可不暴露（读 0）；资产 ID 可仅存 EEPROM |

### 3.2 状态 / 健康区（0x20–0x3F，RO）

`STATUS`（0x01）位定义：

| 位 | 名称 | 含义 |
|----|------|------|
| 0 | `READY` | 节点已初始化、可服务 |
| 1 | `FAULT` | 有已锁存故障（见 `FAULT_FLAGS`） |
| 2 | `OVERTEMP` | 过温 |
| 3 | `MUX_FAULT` | MUX 通道选择异常 |
| 4 | `CFG_DIRTY` | 配置被改动、尚未持久化 |
| 5 | `ALERT` | ALERT 线当前被拉低 |
| 6-7 | 保留 | 0 |

| 偏移 | 名称 | 类型 | 说明 |
|------|------|------|------|
| 0x20 | `FAULT_FLAGS` | u16 | 锁存故障位（与 STATUS 故障对应，写 `ALERT_CLEAR` 清零） |
| 0x22 | `UPTIME_S` | u32 | 上电运行秒数 |
| 0x26 | `TEMP_C10` | i16 | 芯片温度，单位 0.1 °C |
| 0x28 | `VDDA_MV` | u16 | 模拟供电电压，mV |
| 0x2A | `HEARTBEAT` | u8 | 每个主循环递增，master 可判活 |
| 0x2B | `LAST_ERR` | u8 | 最近一次错误码（见 §6） |
| 0x2C | `I2C_OK` | u8 | 可选：上次事务成功计数/标志 |
| 0x2D | `MAX_WRITE_PAYLOAD` | u8 | **FULL only**：镜像 §2 FULL 常量；**LITE 保留（读 0，master 忽略）** |
| 0x2E | `MAX_READ_BURST` | u8 | **FULL only**：同上 |
| 0x2F | `XFER_FLAGS` | u8 | **FULL only**：同上 |

### 3.3 控制区（0x40–0x5F，RW）

| 偏移 | 名称 | 类型 | 说明 |
|------|------|------|------|
| 0x40 | `MUX_CH` | u8 | 通道号：v0_1 为 0..15；v0_1a（ADG1408）为 0..7 |
| 0x41 | `MUX_EN` | u8 | 1=使能，0=禁用（v0_1：~E 低有效；v0_1a：EN 高有效） |
| 0x42 | `ADC_SEL` | u8 | 选择在 `ADC_VAL` 暴露的 ADC 通道 0..3 |
| 0x44 | `ADC_VAL` | u16 | RO：所选 ADC 通道原始值（12-bit） |
| 0x46 | `ADC_ALL` | u16[4] | RO：ADC0..3 原始值（突发读 8 字节） |
| 0x50 | `PWM_CH` | u8 | 选择 PWM 通道（见能力表 PWM.id 映射） |
| 0x51 | `PWM_EN` | u8 | 1=输出使能 |
| 0x52 | `PWM_FREQ_HZ` | u32 | 频率 Hz |
| 0x56 | `PWM_DUTY` | u16 | 占空比，0..10000 = 0.00%..100.00% |
| 0x5E | `ALERT_CTRL` | u8 | 位0：允许拉低 ALERT 线 |
| 0x5F | `ALERT_CLEAR` | u8 | 写 1：清 `FAULT_FLAGS`、释放 ALERT 线 |

### 3.4 能力描述读取（0x60–0x61）

| 偏移 | 名称 | 类型 | 说明 |
|------|------|------|------|
| 0x60 | `CAP_INDEX` | u8 (W) | 选择要读取的能力描述符序号（0..CAP_COUNT-1） |
| 0x61 | `CAP_DESC` | block (R) | 读出 `tnb_cap_desc_t` + 名称字节，见 §4 |

### 3.4.1 通道损耗标定（0x70–0x7F，RO）

| 偏移 | 名称 | 类型 | 说明 |
|------|------|------|------|
| 0x70 | `MUX_LOSS` | i16[8] LE | 各通道 \(R_\mathrm{on}\)，单位 mΩ；连续读 16 字节。写忽略/unsupported。ATtiny EEPROM `[13..28]` 可存标定；**当前 LITE 镜像 I²C 不暴露**（读 0，Flash 预算）。见 `docs/mux-channel-cal.md`。 |

### 3.5 命令邮箱（0x80–0x81，可扩展）

用于将来结构化/变长命令（如批量配置、固件信息），不破坏上面的寄存器语义。

| 偏移 | 名称 | 方向 | 帧格式 |
|------|------|------|--------|
| 0x80 | `CMD` | W | `op(1) | len(1) | payload[len] | [PEC]` |
| 0x81 | `RESP` | R | `status(1) | len(1) | payload[len] | [PEC]` |

v1 至少实现 `op=0x01 PING`（RESP 回 `status=OK, payload="TNB1"`）。

---

## 4. 能力自描述（Capability TLV）

每个节点用一组 `tnb_cap_desc_t` 描述自身资源。master 通过 `CAP_COUNT` + 循环
（写 `CAP_INDEX` → 读 `CAP_DESC`）拉取全部描述符，即可建立“这块板有什么、怎么控”的模型。

```c
typedef struct __attribute__((packed)) {
  uint8_t  type;       /* TNB_CAP_* 资源类型 */
  uint8_t  id;         /* 同类型内的实例编号 */
  uint8_t  access;     /* bit0=可读, bit1=可写 */
  uint8_t  count;      /* 通道/实例数量 */
  uint16_t reg_base;   /* 控制/读取所用的寄存器地址 */
  uint16_t range_min;  /* 取值下限（按 unit 解释） */
  uint16_t range_max;  /* 取值上限 */
  uint8_t  unit;       /* TNB_UNIT_* */
  uint8_t  name_len;   /* 紧随其后的名称字节数（<=16） */
  /* char name[name_len] 紧随其后 */
} tnb_cap_desc_t;
```

资源类型 `TNB_CAP_*`：

| 值 | 名称 | 含义 |
|----|------|------|
| 0x01 | `MUX` | 模拟多路复用通道选择 |
| 0x02 | `ADC` | 模数采集 |
| 0x03 | `PWM` | PWM 输出 |
| 0x04 | `ALERT` | 告警/事件输出线 |
| 0x05 | `GPIO` | 通用 IO |

单位 `TNB_UNIT_*`：

| 值 | 名称 | 含义 |
|----|------|------|
| 0x00 | `NONE` | 无量纲/枚举 |
| 0x01 | `CHANNEL` | 通道序号 |
| 0x02 | `RAW` | 原始 ADC 码 |
| 0x03 | `MV` | 毫伏 |
| 0x04 | `HZ` | 赫兹 |
| 0x05 | `PCT100` | 百分比×100 |

**io-mux v0_1 能力表**（示例）：

| # | type | id | access | count | reg_base | range | unit | name |
|---|------|----|--------|-------|----------|-------|------|------|
| 0 | MUX | 0 | RW | 16 | 0x40 | 0..15 | CHANNEL | `mux16` |
| 1 | ADC | 0 | R | 4 | 0x44 | 0..4095 | RAW | `adc` |
| 2 | PWM | 0 | RW | 4 | 0x50 | 0..10000 | PCT100 | `pwm` |
| 3 | ALERT | 0 | R | 1 | 0x5E | 0..1 | NONE | `alert` |

**io-mux v0_1a** 将 MUX 行改为 `count=8`、`range=0..7`、`name=mux8_hv`（见 `docs/tars-io-mux-v0_1a.md`）。

---

## 5. 发现与地址分配（即插即用）

### 5.1 UDID（16 字节，用于仲裁，MSB 优先）

枚举时用一个 16 字节 UDID 做**逐位仲裁**：I²C 开漏总线上，多个节点同时应答时，
发送“0”的节点在某位胜出，因此 **UDID 数值最小者赢得本轮**，其余检测到仲裁失败后退出。
末尾放入 MCU UID 保证全局唯一、必有唯一赢家。

| 字节 | 内容 |
|------|------|
| 0 | `PROTO_VER` |
| 1 | 设备能力标志（bit0=支持 PEC, bit1=支持 ALERT …） |
| 2-3 | `VENDOR_ID`（大端，便于按字节比较） |
| 4-5 | `PRODUCT_ID`（大端） |
| 6-7 | `FW_VER`（大端） |
| 8 | `BOARD_ID` |
| 9 | 保留 = 0 |
| 10-15 | MCU 96 位 UID 的低 48 位（大端） |

### 5.2 枚举流程（master 侧）

```
1. General Call(0x00) 写 [0x01]           → 所有节点 AR=0，回到“未解析”，仅保留 ARP 应答
2. 循环:
   a. 在 0x61 读 [UDID(16) | pref_addr(1) | PEC]
      · 多节点同时应答 → 开漏仲裁，最小 UDID 的节点完成本次读，其余退出
      · 若 NAK / 读不到 → 枚举结束
   b. 决定分配地址 assigned_addr:
      · 若 pref_addr 尚未被占用 → assigned = pref_addr
      · 否则从地址池取下一个空闲地址
   c. 在 0x61 写 [UDID(16) | assigned_addr(1) | PEC]
      · 仅 UDID 完全匹配的节点采纳该地址，置 AR=1，停止在 0x61 应答
3. 结束后 master 持有 (UDID, addr) 列表；随后对每个 addr 读身份+能力表，建立设备模型。
```

节点侧对应：上电 AR=0、主地址=首选地址、同时应答 0x61；收到与自身 UDID 匹配的
`ASSIGN` 后切换主地址并置 AR=1。热插入的新板上电即处于 AR=0，会在下次枚举被纳入。

### 5.3 快速路径

若总线上所有 `board_id` 唯一，master 可跳过枚举，直接对 `0x10 + board_id` 通信；
仅在检测到冲突（同一首选地址读回的身份/UID 不一致或 PEC 反复失败）时才触发 §5.2 枚举。

### 5.4 FULL + LITE 混合发现（master）

1. 先按 §5.2 **ARP** 收割 `PROFILE_FULL` 节点（ARP 结果为该地址的权威条目）。
2. 再扫描 `0x10..0x2F`：对 ACK 且 `VENDOR_ID=TARS` 的地址读身份。
   - 地址**未**在表中 → 作为静态/LITE 节点加入。
   - 地址**已**在表中 → **不覆盖**；若 `board_id` / `product_id` / `UID` 不一致则标记 `conflict`。
3. LITE 节点（如 ATtiny13A）不响应 `0x61`，仅靠 EEPROM `board_id` 静态地址被步骤 2 发现。

### 5.5 无工厂 UID 的 MCU：EEPROM 布局

| 偏移 | 长度 | 内容 |
|------|------|------|
| 0 | 1 | `board_id`（0..31）；`0xFF` 视为 0 |
| 1 | 12 | 资产 UID（烧录脚本写入；非芯片出厂值） |
| 13 | 16 | `ron_mohm[8]`：LE `i16`，单位 mΩ；全 `0xFF` = 未标定。协议上对应 `MUX_LOSS`；LITE 固件暂不通过 I²C 镜像 |

详见 `docs/mux-channel-cal.md`。

---

## 6. 错误码（`LAST_ERR` / 命令 RESP status）

与 TARS 主控 `tars_status_t` 的负值约定同源，但在总线上用无符号单字节表示：

| 值 | 名称 | 含义 |
|----|------|------|
| 0x00 | `TNB_OK` | 成功 |
| 0x01 | `TNB_ERR_PARAM` | 参数非法（寄存器/取值越界） |
| 0x02 | `TNB_ERR_CRC` | PEC 校验失败 |
| 0x03 | `TNB_ERR_STATE` | 状态不允许（如未 READY） |
| 0x04 | `TNB_ERR_UNSUPPORTED` | 不支持的寄存器/命令 |
| 0x05 | `TNB_ERR_BUSY` | 资源忙 |

---

## 7. 告警（ALERT）

> ADG1408（PCB `.a` / HV 变体）的 **EN 为高电平有效**：EN=高使能，EN=低全关断。
> ATtiny13A 板将 EN 硬件常使能时，协议寄存器 `MUX_EN` 读恒为 1、写忽略。

（以下 ALERT 段适用于带 EVENTOUT 的 F030 板；ATtiny13A lite 节点无 ALERT。）

io-mux（F030）将 EVENTOUT/PA15（J8）配置为 **GPIO 开漏输出、低有效**，多块板可 wire-OR 到
master 的一个中断输入：

- 当任一锁存故障置位且 `ALERT_CTRL.bit0=1` 时，节点拉低 ALERT 线并置 `STATUS.ALERT`。
- master 检测到下降沿后（按**电平**语义处理）：
  - 简单方案：轮询各已知节点的 `STATUS`/`FAULT_FLAGS` 定位故障源；
  - 或用 ARA（0x0C）读一字节直接获得告警节点地址。
- master 处理后向该节点写 `ALERT_CLEAR=1`，节点清 `FAULT_FLAGS` 并释放 ALERT 线。
  若线仍为低，说明还有别的节点在告警，继续轮询直到线释放回高。

### 电气约束（多板并联的前提）

- **必须开漏、低有效**：所有节点的 ALERT 引脚只能开漏输出、低有效，故障时拉低、
  平时释放（高阻）。多块板的 ALERT 直接并到 master 的**同一根** EXTI 输入，形成
  wire-OR：任一节点拉低即触发。
- **禁止推挽**：绝不能配成推挽输出——两块板一高一低会短路。
- **禁止使用 Cortex-M 的 EVENTOUT(SEV) 复用功能**：该功能输出的是推挽的单周期
  脉冲（由 `SEV` 指令驱动），既无法维持告警电平、也不能并联。原理图网络名虽为
  `EVENTOUT`，固件只把 PA15 当普通开漏 GPIO 用。
- **上拉只放 master 端**：整条 ALERT 线只在 master 端放一颗上拉（~4.7k–10k，或用
  master 内部上拉）。各 io-mux 从机端**不带上拉**（J8 上无上拉）。

### master（tars, STM32F429）接收引脚

- 需要一个**空闲、支持 EXTI、可上拉**的 GPIO 输入；EXTI 按引脚号共享，选一个引脚号
  未被占用的空闲脚。
- 推荐候选：**PD4 / PD5 / PD7**（DISC1 上为 NOR/PSRAM 信号，SDRAM-only 板未用，已在
  pinmap 中作通用 GPIO 引出）。配置为输入 + 上拉 + 下降沿 EXTI。
- 避开 PA0（用户按键 B1，占 EXTI0）及各 PWM/DAC 复用脚。最终选脚建议与所选 I²C 走同
  一排线。

---

## 8. 典型时序示例

发现并读取一个 io-mux 的能力：
```
[枚举] GC(0x00)<-[01] ; 0x61 R ->UDID/pref ; 0x61 W ->UDID/assign
[身份] 0x10 W[0x00] ; Sr R -> PROTO_VER,STATUS,VENDOR,PRODUCT,FW,BOARD,ADDR,CAP_COUNT...
[能力] for i in 0..CAP_COUNT-1: 0x10 W[0x60,i] ; 0x10 W[0x61] Sr R -> tnb_cap_desc_t+name
```
选通 MUX 第 7 路并使能：
```
0x10 W[0x40, 0x07]      ; MUX_CH = 7
0x10 W[0x41, 0x01]      ; MUX_EN = 1
```
读全部 4 路 ADC：
```
0x10 W[0x46] ; Sr R -> 8 字节 (adc0_lo,adc0_hi, ... adc3_lo,adc3_hi)
```
轮询健康：
```
0x10 W[0x01] ; Sr R -> STATUS ; (若 FAULT) 0x10 W[0x20] Sr R -> FAULT_FLAGS
```

---

## 9. 版本与兼容

- 首字节 `PROTO_VER` 允许 master 判断协议版本并降级处理。
- 能力表使 master 不必硬编码寄存器；新增资源类型只需扩展 `TNB_CAP_*` 与能力表。
- 命令邮箱（0x80/0x81）为向后兼容的扩展点。

本规范的机器可读定义见 `firmware/App/proto/tnb_protocol.h`（master 与 slave 共用同一份头文件，避免协议漂移）。
