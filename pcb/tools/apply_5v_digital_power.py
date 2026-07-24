#!/usr/bin/env python3
"""Apply full-5V digital domain + I2C power protection to tars-io-mux.a schematic.

Connectivity for new parts is **net labels / power symbols only** — no wires.

J1/J2 pinout (unchanged): 1=GND, 2=VIN_5V, 3=SDA, 4=SCL

Changes:
  - Digital rail VCC → +5V (ATtiny / pullups / LED)
  - Connector pin2 net → VIN_5V; local +5V after PTC + Schottky
  - TVS + bulk/bypass on +5V; PRTR5V0U2X on SDA/SCL
  - ADG1408: ±12V bulk caps; 33Ω series on A0/A1/A2/EN
"""

from __future__ import annotations

import math
import re
import shutil
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCH = ROOT / "tars-io-mux.a.kicad_sch"
SYM_DIR = Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols")
PROJECT = "tars-io-mux.a"
SHEET_UUID = "d6d08b3b-298b-4588-b036-f82fe1b77657"
MARKER = "full 5V digital domain"


def uid() -> str:
    return str(uuid.uuid4())


def extract_symbol_block(text: str, name: str) -> str:
    matches = list(re.finditer(rf'(?m)^\t\(symbol "{re.escape(name)}"', text))
    start = matches[0].start() if matches else text.find(f'(symbol "{name}"')
    if start < 0:
        raise KeyError(name)
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return text[start : i + 1]
    raise RuntimeError(name)


def parse_pins(lib_file: str, name: str) -> dict[str, tuple[float, float]]:
    block = extract_symbol_block((SYM_DIR / lib_file).read_text(), name)
    pins: dict[str, tuple[float, float]] = {}
    for m in re.finditer(
        r'\(pin \w+ line\s+\(at ([-0-9.]+) ([-0-9.]+) ([0-9]+)\)', block
    ):
        rest = block[m.end() : m.end() + 800]
        num_m = re.search(r'\(number "([^"]+)"', rest)
        if num_m:
            pins[num_m.group(1)] = (float(m.group(1)), float(m.group(2)))
    return pins


def pin_at(
    pins: dict[str, tuple[float, float]],
    xy: tuple[float, float],
    pin: str,
    rot: float = 0,
) -> tuple[float, float]:
    px, py = pins[pin]
    x, y = px, -py  # symbol +Y up → sheet +Y down
    r = math.radians(rot)
    xr = x * math.cos(r) - y * math.sin(r)
    yr = x * math.sin(r) + y * math.cos(r)
    g = 1.27
    return (
        round(round((xy[0] + xr) / g) * g, 2),
        round(round((xy[1] + yr) / g) * g, 2),
    )


def embed_lib(text: str, lib_file: str, name: str, embed_as: str) -> str:
    if f'(symbol "{embed_as}"' in text:
        return text
    block = extract_symbol_block((SYM_DIR / lib_file).read_text(), name)
    short = embed_as.split(":")[-1]
    block = block.replace(f'(symbol "{name}"', f'(symbol "{embed_as}"', 1)
    block = block.replace(f'(symbol "{name}_', f'(symbol "{short}_')
    if block.startswith("\t(symbol"):
        block = "\t" + block
    marker = "\t(lib_symbols\n"
    idx = text.find(marker)
    if idx < 0:
        raise RuntimeError("lib_symbols not found")
    return text[: idx + len(marker)] + block + "\n" + text[idx + len(marker) :]


def fmt_label(
    net: str,
    at: tuple[float, float],
    *,
    rot: int = 0,
    justify: str = "left bottom",
) -> str:
    return f"""\t(label "{net}"
\t\t(at {at[0]} {at[1]} {rot})
\t\t(effects
\t\t\t(font
\t\t\t\t(size 1.27 1.27)
\t\t\t)
\t\t\t(justify {justify})
\t\t)
\t\t(uuid "{uid()}")
\t)
"""


def fmt_global_label(
    net: str,
    at: tuple[float, float],
    *,
    rot: int = 0,
    justify: str = "left",
) -> str:
    return f"""\t(global_label "{net}"
\t\t(shape input)
\t\t(at {at[0]} {at[1]} {rot})
\t\t(effects
\t\t\t(font
\t\t\t\t(size 1.27 1.27)
\t\t\t)
\t\t\t(justify {justify})
\t\t)
\t\t(uuid "{uid()}")
\t\t(property "Intersheetrefs" "${{INTERSHEET_REFS}}"
\t\t\t(at {at[0]} {at[1]} 0)
\t\t\t(hide yes)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t)
\t\t)
\t)
"""


def fmt_text(text: str, at: tuple[float, float], size: float = 1.27) -> str:
    return f"""\t(text "{text}"
\t\t(exclude_from_sim no)
\t\t(at {at[0]} {at[1]} 0)
\t\t(effects
\t\t\t(font
\t\t\t\t(size {size} {size})
\t\t\t)
\t\t\t(justify left bottom)
\t\t)
\t\t(uuid "{uid()}")
\t)
"""


def fmt_symbol_instance(
    lib_id: str,
    ref: str,
    value: str,
    xy: tuple[float, float],
    pins: list[str],
    *,
    rot: float = 0,
    footprint: str = "",
    datasheet: str = "",
) -> str:
    pin_block = "\n".join(f'\t\t(pin "{p}"\n\t\t\t(uuid "{uid()}")\n\t\t)' for p in pins)
    return f"""\t(symbol
\t\t(lib_id "{lib_id}")
\t\t(at {xy[0]} {xy[1]} {int(rot)})
\t\t(unit 1)
\t\t(body_style 1)
\t\t(exclude_from_sim no)
\t\t(in_bom yes)
\t\t(on_board yes)
\t\t(in_pos_files yes)
\t\t(dnp no)
\t\t(uuid "{uid()}")
\t\t(property "Reference" "{ref}"
\t\t\t(at {xy[0] + 2.54} {xy[1] - 5.08} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t\t(justify left)
\t\t\t)
\t\t)
\t\t(property "Value" "{value}"
\t\t\t(at {xy[0] + 2.54} {xy[1] + 2.54} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t\t(justify left)
\t\t\t)
\t\t)
\t\t(property "Footprint" "{footprint}"
\t\t\t(at {xy[0]} {xy[1]} 0)
\t\t\t(hide yes)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t)
\t\t)
\t\t(property "Datasheet" "{datasheet}"
\t\t\t(at {xy[0]} {xy[1]} 0)
\t\t\t(hide yes)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t)
\t\t)
\t\t(property "Description" ""
\t\t\t(at {xy[0]} {xy[1]} 0)
\t\t\t(hide yes)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t)
\t\t)
{pin_block}
\t\t(instances
\t\t\t(project "{PROJECT}"
\t\t\t\t(path "/{SHEET_UUID}"
\t\t\t\t\t(reference "{ref}")
\t\t\t\t\t(unit 1)
\t\t\t\t)
\t\t\t)
\t\t)
\t)
"""


def insert_before_sheet_instances(text: str, chunk: str) -> str:
    for marker in ("\n\t(sheet_instances", "\n\t(embedded_fonts"):
        idx = text.find(marker)
        if idx >= 0:
            return text[:idx] + "\n" + chunk + text[idx:]
    return text + "\n" + chunk


def set_power_value_at(text: str, x: float, y: float, value: str) -> str:
    m = re.search(
        rf'\(lib_id "power:VDD"\)\n\t\t\(at {x} {y} 0\)[\s\S]*?'
        rf'\(property "Value" "[^"]*"',
        text,
    )
    if not m:
        raise KeyError(f"power at {x},{y}")
    head, _, _ = m.group(0).rpartition('(property "Value" "')
    return text[: m.start()] + head + f'(property "Value" "{value}"' + text[m.end() :]


def cap_hi_lo(
    pins: dict[str, tuple[float, float]], xy: tuple[float, float]
) -> tuple[tuple[float, float], tuple[float, float]]:
    """Return (top/higher-potential side, bottom) pin positions for vertical C."""
    a, b = pin_at(pins, xy, "1"), pin_at(pins, xy, "2")
    if a[1] > b[1]:
        a, b = b, a
    return a, b  # hi=smaller sheet-y (top), lo=bottom


def main() -> None:
    if not SCH.exists():
        raise SystemExit(f"missing {SCH}")

    bak = SCH.with_suffix(".kicad_sch.bak-5v")
    if not bak.exists():
        shutil.copy2(SCH, bak)
        print(f"Backup: {bak}")

    text = SCH.read_text()
    if MARKER in text and "PRTR5V0U2X" in text:
        raise SystemExit(
            "Already applied. Restore from .bak-5v to re-run:\n"
            f"  cp {bak} {SCH}"
        )

    for lib_file, name, embed_as in [
        ("Device.kicad_sym", "Polyfuse", "Device:Polyfuse"),
        ("Device.kicad_sym", "D_Schottky", "Device:D_Schottky"),
        ("Device.kicad_sym", "D_TVS", "Device:D_TVS"),
        ("power.kicad_sym", "+5V", "power:+5V"),
        ("Power_Protection.kicad_sym", "PRTR5V0U2X", "Power_Protection:PRTR5V0U2X"),
    ]:
        text = embed_lib(text, lib_file, name, embed_as)

    # All digital VCC → +5V; connector feed → VIN_5V
    text = text.replace('(property "Value" "VCC"', '(property "Value" "+5V"')
    text = set_power_value_at(text, 67.31, 83.82, "VIN_5V")

    pins_pf = parse_pins("Device.kicad_sym", "Polyfuse")
    pins_d = parse_pins("Device.kicad_sym", "D_Schottky")
    pins_tvs = parse_pins("Device.kicad_sym", "D_TVS")
    pins_c = parse_pins("Device.kicad_sym", "C")
    pins_r = parse_pins("Device.kicad_sym", "R")
    pins_prtr = parse_pins("Power_Protection.kicad_sym", "PRTR5V0U2X")

    chunks: list[str] = []

    # ---- notes (left margin) ----
    chunks.append(fmt_text(f"DIGITAL 5V POWER + I2C PROTECTION ({MARKER})", (10.16, 64.77), 1.5))
    chunks.append(
        fmt_text(
            "J1/J2: 1=GND 2=VIN_5V 3=SDA 4=SCL | +5V = VIN via F1(PTC)+D2(SS14) | MCU=+5V (no 3V3 LDO)",
            (10.16, 67.31),
        )
    )
    chunks.append(
        fmt_text(
            "R5/R6 10k to +5V: ONE set per bus (populate on one node; else DNP). External pullups only — no MCU internal pullups (TNB §0)",
            (10.16, 69.85),
        )
    )
    chunks.append(
        fmt_text(
            "Net labels only (no wires): VIN_5V -> F1 -> 5V_PRE -> D2 -> +5V",
            (10.16, 72.39),
        )
    )

    # ---- protection chain (labels only) ----
    # VIN_5V -- F1 -- 5V_PRE -- D2(Schottky) -- +5V
    #                              +-- D3 TVS -- GND
    #                              +-- C1/C2 -- GND
    f1_xy = (25.4, 86.36)
    d2_xy = (45.72, 96.52)
    d3_xy = (66.04, 96.52)
    c1_xy = (86.36, 86.36)
    c2_xy = (96.52, 86.36)

    chunks.append(
        fmt_symbol_instance(
            "Device:Polyfuse",
            "F1",
            "0.5A",
            f1_xy,
            ["1", "2"],
            footprint="Fuse:Fuse_1206_3216Metric",
        )
    )
    chunks.append(
        fmt_symbol_instance(
            "Device:D_Schottky",
            "D2",
            "SS14",
            d2_xy,
            ["1", "2"],
            rot=180,  # A left (5V_PRE), K right (+5V)
            footprint="Diode_SMD:D_SMA",
        )
    )
    chunks.append(
        fmt_symbol_instance(
            "Device:D_TVS",
            "D3",
            "SMBJ5.0A",
            d3_xy,
            ["1", "2"],
            rot=270,
            footprint="Diode_SMD:D_SMB",
        )
    )
    chunks.append(
        fmt_symbol_instance(
            "Device:C",
            "C1",
            "10uF/10V",
            c1_xy,
            ["1", "2"],
            footprint="Capacitor_SMD:C_0805_2012Metric",
        )
    )
    chunks.append(
        fmt_symbol_instance(
            "Device:C",
            "C2",
            "100nF",
            c2_xy,
            ["1", "2"],
            footprint="Capacitor_SMD:C_0603_1608Metric",
        )
    )

    f1_top, f1_bot = pin_at(pins_pf, f1_xy, "1"), pin_at(pins_pf, f1_xy, "2")
    if f1_top[1] > f1_bot[1]:
        f1_top, f1_bot = f1_bot, f1_top
    chunks.append(fmt_global_label("VIN_5V", f1_top))
    chunks.append(fmt_label("5V_PRE", f1_bot, justify="left top"))

    d2_k = pin_at(pins_d, d2_xy, "1", 180)
    d2_a = pin_at(pins_d, d2_xy, "2", 180)
    # A on left = 5V_PRE, K on right = +5V
    left, right = (d2_a, d2_k) if d2_a[0] < d2_k[0] else (d2_k, d2_a)
    chunks.append(fmt_label("5V_PRE", left, justify="right bottom"))
    chunks.append(fmt_global_label("+5V", right))

    d3_a = pin_at(pins_tvs, d3_xy, "1", 270)
    d3_b = pin_at(pins_tvs, d3_xy, "2", 270)
    d3_hi, d3_lo = (d3_a, d3_b) if d3_a[1] < d3_b[1] else (d3_b, d3_a)
    chunks.append(fmt_global_label("+5V", d3_hi))
    chunks.append(fmt_global_label("GND", d3_lo))

    c1_hi, c1_lo = cap_hi_lo(pins_c, c1_xy)
    c2_hi, c2_lo = cap_hi_lo(pins_c, c2_xy)
    chunks.append(fmt_global_label("+5V", c1_hi))
    chunks.append(fmt_global_label("GND", c1_lo))
    chunks.append(fmt_global_label("+5V", c2_hi))
    chunks.append(fmt_global_label("GND", c2_lo))

    # MCU local bulk
    c8_xy = (113.03, 142.24)
    chunks.append(
        fmt_symbol_instance(
            "Device:C",
            "C8",
            "1uF",
            c8_xy,
            ["1", "2"],
            footprint="Capacitor_SMD:C_0603_1608Metric",
        )
    )
    c8_hi, c8_lo = cap_hi_lo(pins_c, c8_xy)
    chunks.append(fmt_global_label("+5V", c8_hi))
    chunks.append(fmt_global_label("GND", c8_lo))
    chunks.append(fmt_text("U1 local bulk C8", (105.41, 147.32)))

    # ---- I2C ESD ----
    prtr_xy = (25.4, 129.54)
    chunks.append(
        fmt_symbol_instance(
            "Power_Protection:PRTR5V0U2X",
            "D4",
            "PRTR5V0U2X",
            prtr_xy,
            ["1", "2", "3", "4"],
            footprint="Package_TO_SOT_SMD:SOT-143",
            datasheet="https://assets.nexperia.com/documents/data-sheet/PRTR5V0U2X.pdf",
        )
    )
    chunks.append(fmt_global_label("GND", pin_at(pins_prtr, prtr_xy, "1")))
    chunks.append(
        fmt_label("I2C_SDA", pin_at(pins_prtr, prtr_xy, "2"), justify="right bottom")
    )
    chunks.append(
        fmt_label("I2C_SCL", pin_at(pins_prtr, prtr_xy, "3"), justify="left bottom")
    )
    chunks.append(fmt_global_label("+5V", pin_at(pins_prtr, prtr_xy, "4")))
    chunks.append(fmt_text("I2C ESD D4", (12.7, 147.32)))

    # ---- ADG1408 bulk + series R ----
    chunks.append(fmt_text("ADG1408 SUPPLY / CTRL SI", (152.4, 68.58), 1.5))
    chunks.append(fmt_text("C20/C21=100nF at U2; C22/C23=1uF bulk", (152.4, 72.39)))

    for ref, net, xy in [
        ("C22", "+12V", (152.4, 78.74)),
        ("C23", "-12V", (165.1, 78.74)),
    ]:
        chunks.append(
            fmt_symbol_instance(
                "Device:C",
                ref,
                "1uF/25V",
                xy,
                ["1", "2"],
                footprint="Capacitor_SMD:C_0805_2012Metric",
            )
        )
        hi, lo = cap_hi_lo(pins_c, xy)
        chunks.append(fmt_global_label(net, hi))
        chunks.append(fmt_global_label("GND", lo))

    for old, new, y in [
        ("MUX_A0", "A0", 106.68),
        ("MUX_A1", "A1", 109.22),
        ("MUX_A2", "A2", 111.76),
        ("MUX_EN", "EN", 116.84),
    ]:
        text = text.replace(
            f'(label "{old}"\n\t\t(at 193.04 {y} 180)',
            f'(label "{new}"\n\t\t(at 193.04 {y} 180)',
            1,
        )

    for ref, n_mcu, n_adg, y in [
        ("R10", "MUX_A0", "A0", 106.68),
        ("R11", "MUX_A1", "A1", 109.22),
        ("R12", "MUX_A2", "A2", 111.76),
        ("R13", "MUX_EN", "EN", 116.84),
    ]:
        xy = (175.26, y)
        chunks.append(
            fmt_symbol_instance(
                "Device:R",
                ref,
                "33",
                xy,
                ["1", "2"],
                rot=90,
                footprint="Resistor_SMD:R_0603_1608Metric",
            )
        )
        p1, p2 = pin_at(pins_r, xy, "1", 90), pin_at(pins_r, xy, "2", 90)
        left, right = (p1, p2) if p1[0] < p2[0] else (p2, p1)
        chunks.append(fmt_label(n_mcu, left, justify="right bottom"))
        chunks.append(fmt_label(n_adg, right, justify="left bottom"))

    chunks.append(fmt_text("33R series to ADG1408 A0/A1/A2/EN", (168.91, 121.92)))

    if "(comment 1" in text:
        text = re.sub(
            r'\(comment 1 "[^"]*"\)',
            '(comment 1 "v0_1a: ADG1408 + full 5V digital / I2C protected")',
            text,
            count=1,
        )

    text = insert_before_sheet_instances(text, "".join(chunks))
    SCH.write_text(text)
    print(f"Wrote {SCH} ({SCH.stat().st_size} bytes) — label-only connectivity")


if __name__ == "__main__":
    main()
