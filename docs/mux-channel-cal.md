# tars-io-mux — 多路复用通道损耗标定（设计草案）

本文档描述 **ADG1408（v0_1a / `mux8_hv`）** 通道损耗/导通电阻的标定方法、所需工具、数据格式与实现状态。  
ATtiny13A：`flash.sh --ron-mohm` 可写入 EEPROM `[13..28]`；**当前 LITE 镜像不在 I²C 暴露 `MUX_LOSS`**（Flash 预算，读为 0）。台架自动标定与 master 修正仍待落地。

相关工程：

| 路径 | 角色 |
|------|------|
| `firmware/attiny13a/` | 量产从机（1 KB Flash，资源极紧） |
| `firmware/stm32f030/` | 可选 full 变体 |
| `shared/tnb/` | 协议寄存器真源 |
| `/Users/mini/Projects/hw-lab/tars` | master / AWG / I²C 切通道 |
| benchgate | 台架采数、Session、仪器抽象 |

---

## 1. 目标与非目标

### 1.1 目标

1. 为每块板的 8 路模拟通道建立可追溯的标定表（按 UID / `board_id`）。
2. 供 master 在测量链路中做 **数据修正**（修正逻辑在主机，不在 mux 固件内）。
3. 主标定量以 **直流导通电阻 \(R_\mathrm{on}\)** 为主；低频交流插入损耗仅作抽检。
4. 标定写入 ATtiny13A EEPROM（ISP / `flash.sh --ron-mohm`），经 I²C **只读** 寄存器吐出；文件 yaml 作台架备份。

### 1.2 非目标（本阶段不做）

- 固件内实时补偿。
- I²C 在线写入标定（ATtiny Flash  Tight；写路径需另挤空间）。
- RF 宽带 S 参数全频标定（见 §5，频谱仪边界）。
- 四线 Kelvin 绝对 mΩ 级计量（现有 UT61E 做不到）。
- STM32F030 变体同寄存器（另排期）。

---

## 2. 物理量与修正模型

ADG1408 典型 \(R_\mathrm{on}\) 为数欧量级；精密路由场景下，通道差与负载分压误差才是修正对象。

### 2.1 主表：导通电阻

对选中通道 \(ch\)：

\[
R_\mathrm{on}[ch] = R_\mathrm{COM\leftrightarrow I_{ch}}
\]

存表建议：`int16_t ron_mohm[8]`，单位 **毫欧**（例如 4120 = 4.120 Ω）。

已知负载 \(R_L\)（COM 侧）时，主机修正：

\[
V_\mathrm{corr} = V_\mathrm{meas} \cdot \frac{R_L + R_\mathrm{on}[ch]}{R_L}
\]

若应用是「源在 Ix、高阻读 COM」且负载已知，也可把表解释为相对 ch0 的增益比；实现时在 yaml 里写明 `method`。

### 2.2 可选抽检：低频插入损耗

固定源、固定负载、频率 \(f\)：

\[
IL_\mathrm{dB}[ch] = 20\log_{10}\frac{V_\mathrm{COM}}{V_\mathrm{src}}
\]

用途：验证通道相对排序与 DC 表一致；**不替代** \(R_\mathrm{on}\) 主表。

### 2.3 寄存器 / EEPROM 布局（ATtiny13A 已实现）

见 `shared/tnb/tnb_protocol.h`：

| EEPROM 偏移 | 长度 | 内容 |
|-------------|------|------|
| 0 | 1 | `board_id` |
| 1..12 | 12 | UID |
| 13..28 | 16 | `ron_mohm[8]` little-endian `i16`（mΩ） |

| I²C | 内容 |
|-----|------|
| `TNB_REG_MUX_LOSS` `0x70`..`0x7F` | 上表 16 字节只读镜像；写 → `TNB_ERR_UNSUPPORTED` |
| 未烧录 | 字节为 `0xFF`（主机应视为未标定） |

烧录：`firmware/attiny13a/scripts/flash.sh … --ron-mohm v0,…,v7`  
CRC/`cal_ver` 暂不占用 EEPROM（省空间；需要时可另开 yaml 字段）。

---

## 3. 所需工具

### 3.1 必选（主标定）

| 工具 | 本台架标识 | 用途 |
|------|------------|------|
| 万用表 UNI-T UT61E | benchgate `dmm_bench` | DC \(R_\mathrm{on}\) / 压降法电压 |
| TNB 主控切通道 | `tars` I²C / shell | 写 `MUX_CH` 0..7 |
| 被测板 | tars-io-mux `.a` | ±12 V（J9）+ 数字 5 V 正常供电 |
| benchgate | `lab_read` 等 | 采数、Session 落盘 |

夹具要点：

- 同一对表笔测完全部通道；先短接测 \(R_\mathrm{lead}\)，再扣减。
- 未选中通道悬空/高阻，避免串扰。
- 接线尽量短；COM / Ix 接触可靠（同轴 J3、排针 J4）。

### 3.2 推荐（低频抽检）

| 工具 | 标识 | 用途 |
|------|------|------|
| tars DAC/AWG | `tars_disc`（shell） | 低频正弦/直流源（0…~3.3 V，驱动弱） |
| 示波器 Rigol DS1104Z | `scope_main` | \(V_\mathrm{src}\) / \(V_\mathrm{COM}\) 比值 |

注意：benchgate `roles.awg` 当前可为 `null`；AC 抽检可先走 `tars_shell` 手工/脚本，不必等 AWG 角色绑定。

### 3.3 可选（RF / 布局抽检）

| 工具 | 标识 | 用途 |
|------|------|------|
| HTOOL SA-8 | `sa8_bench`（sa / rfgen / vna） | ≥35 MHz 的 S21/S11 等，见 §5 |

### 3.4 明确不够 / 勿依赖

| 缺口 | 说明 |
|------|------|
| 四线电阻 / 源表 | UT61E 两线，绝对 mΩ 精度有限；以通道相对差为主 |
| tars 强驱动 / 双极性满摆幅 | DAC 弱、单端 0…3.3 V，不能代表 ±12 V 全量程 Ron 曲线 |
| SA-8 做主标定 | 最低 35 MHz，远离本板精密模拟工作频段（见 §5） |

---

## 4. 标定工作流

```text
夹具就绪 → DC Ron 主标定（8ch）→ [可选] 低频 IL 抽检
       → Session + cal yaml 落盘 → 主机按 UID 查表使用
       → [未来] ISP 写 EEPROM / 固件 I²C RO 暴露
```

### 4.1 准备

1. 数字 5 V、模拟 ±12 V 上电；I²C 可写 `MUX_CH`。
2. DMM 电阻档或电压档就绪；`benchgate lab list --design pcb` 确认仪器在线。
3. 记录环境：温度（若有）、供电、夹具描述、软件版本。

### 4.2 主流程：DC \(R_\mathrm{on}\)

**方法 A — 电阻档（默认，快）**

对每个 `ch ∈ 0..7`：

1. 写 `MUX_CH = ch`。
2. DMM 接 COM ↔ I_ch，读 \(R_\mathrm{raw}\)。
3. \(R_\mathrm{on} = R_\mathrm{raw} - R_\mathrm{lead}\)。
4. 多次读数取中值，写入 session。

**方法 B — 压降法（更稳，可选）**

1. 已知小电流 \(I\)（外串电阻 + 已知电压；勿让 tars 过载）。
2. 测开关两端压降 \(V\)。
3. \(R_\mathrm{on} = V / I\)。

### 4.3 抽检：低频插入损耗（可选）

1. 固定负载（如 COM–GND 10 kΩ），写入元数据。
2. tars 输出正弦到某一 Ix；示波器双通道比值得 \(IL\)。
3. 扫 8 通道，检查与 DC \(R_\mathrm{on}\) 相对排序是否一致。
4. 频率取 tars 舒适区（数百 Hz～数 kHz 即可）。

### 4.4 验收建议

| 检查 | 建议 |
|------|------|
| 量级 | 单通道 \(R_\mathrm{on}\) 落在 datasheet 合理区（数 Ω 量级） |
| 重复性 | 拆接重测，通道差抖动小于应用预算（自行定，如 <50 mΩ） |
| 一致性 | AC 抽检相对好坏顺序与 DC 表一致 |
| 追溯 | session id、UID、仪器、方法写入 cal 文件 |

### 4.5 产出文件（建议）

路径建议：`pcb/models/captured/cal/<uid_or_board_id>.yaml`

```yaml
product: mux8_hv
product_id: 0x0002
uid: "aabbccddeeff001122334455"   # 12 字节 hex
board_id: 0
method: dc_ron_mohm                 # dc_ron_mohm | dc_vdrop | ...
cal_ver: 1
ref_channel: 0
ron_mohm: [4120, 4205, 4188, 4150, 4220, 4190, 4175, 4210]
il_cB: null                         # 可选：0.01 dB 单位；null=未测
load_ohm: null                      # 压降法或 IL 时填写
freq_hz: null
temperature_C: null
instruments:
  dmm: dmm_bench
  scope: scope_main                 # 可选
  stim: tars_disc                   # 可选
session_ids:
  - 20260718T......_xxxx
notes: "lead null 0.18 ohm subtracted"
```

主机侧：优先读 I²C `0x70` 起 16 字节；全 `0xFF` 或读失败时回退本地 `cal/*.yaml`（按 UID）。

---

## 5. HTOOL SA-8 有没有用？

**仪器能力（本台架已接入 benchgate）**

| 项 | 值 |
|----|-----|
| 品牌/型号 | HTOOL SA-8 |
| 频率 | 约 **35 MHz … 6.2 GHz** |
| 角色 | `sa` / `rfgen` / `vna`（`lab_sa_sweep`、`lab_sa_sparam`、`lab_sa_cal` 等） |
| S 参数 | 支持 **S11 / S21 / SWR**（标量网络类，需按仪器流程做校准件） |

**对 mux 通道损耗主标定：基本没用，不要纳入主流程。**

原因：

1. **频段不对口** — 本板用途是精密模拟路由（Howland Rset、低频/准直流信号）。关心的是数 Ω 级 \(R_\mathrm{on}\) 与通道匹配；工作频段远在 35 MHz 以下。SA-8 测不到「音频～百 kHz」插入损耗。
2. **S21@≥35 MHz 量的是另一回事** — 封装寄生、走线、连接器、探头/夹具阻抗，而不是 datasheet 意义上的低频 \(R_\mathrm{on}\)。数值不能直接填进 `ron_mohm[]` 给 master 做分压修正。
3. **接口与电平** — J3/J4、ADG1408、±12 V 模拟开关不是 50 Ω RF 前端；硬接 SA-8 还要衰减、巴伦/匹配，夹具本身误差可能淹没通道差。

**仍然有用的场景（可选、单独文档/门限）：**

| 场景 | 用法 |
|------|------|
| PCB/连接器高频串扰或隔离抽检 | 校准后测通道间泄漏趋势（定性） |
| 若未来有 RF 级应用变体 | S21 通带/隔离作 layout 签核，**不进** `ron_mohm` 主表 |
| 夹具/线缆自检 | 直通校准、线损摸底 |

结论：**主标定 = UT61E（+ 可选 tars/DS1104）；SA-8 = 可选 RF/布局旁路，不阻塞、不替代通道损耗表。**

---

## 6. 未来实现清单（供排期）

### 6.1 台架 / benchgate（优先）

- [ ] 脚本：循环 `MUX_CH` 0..7 + `lab_read`（DMM）→ 写 session + `cal/*.yaml`
- [ ] lead null 步骤与元数据字段
- [ ] 可选：tars 激励 + `lab_capture_waveform` 双通道比值抽检
- [ ] gate/验收：量级与重复性阈值（项目自定）

### 6.2 协议 / 固件

- [x] `tnb_protocol.h`：`TNB_REG_MUX_LOSS`、`TNB_EE_MUX_LOSS*` 常量
- [ ] ATtiny LITE：I²C `MUX_LOSS` RO（EEPROM 镜像；需先挤 Flash）
- [x] ATtiny13A：I²C **只读** 流式读 EEPROM 标定块
- [x] `flash.sh`：`--ron-mohm` 写入 EEPROM
- [ ] STM32F030 变体：同寄存器语义（本阶段不做）
- [ ] master（tars）：读标定块或本地 yaml，应用 §2.1 修正

### 6.3 明确不做（除非需求变更）

- ATtiny 上 I²C 在线写 EEPROM（需砍功能或换 MCU）
- 用 SA-8 S21 生成主标定表
- 固件内按通道实时补偿

---

## 7. 资源约束备忘（ATtiny13A）

以 `firmware/attiny13a && make size` 为准（实现后约 Flash ~1004 B / SRAM ~20 B）：

| 资源 | 容量 | 余量含义 |
|------|------|----------|
| Flash | 1024 B | 只读路径已逼近上限；勿再加在线写 EEPROM |
| SRAM | 64 B | 标定表勿整表进 RAM，从 EEPROM 流式读 |
| EEPROM | 64 B | board_id+UID+ron 后仍有空闲；CRC 可选 |

---

## 8. 修订记录

| 日期 | 说明 |
|------|------|
| 2026-07-18 | 初稿：DC 主标定、工具清单、SA-8 边界、未来实现项 |
| 2026-07-18 | ATtiny13A：`flash.sh --ron-mohm` EEPROM；I²C `MUX_LOSS` RO 暂未装入 LITE |
| 2026-07-22 | 文档与 LITE 实现对齐：I²C 无 MUX_LOSS/UID |
