#!/usr/bin/env python3
"""Build tars-io-mux v0_1a from v0_1 via raw text edits (no full-file sexp roundtrip)."""

from __future__ import annotations

import json
import math
import re
import shutil
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "tars-io-mux.v0_1.kicad_sch"
DST = ROOT / "tars-io-mux.v0_1a.kicad_sch"
PRO = ROOT / "tars-io-mux.a.kicad_pro"
SYM_DIR = Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols")

U2_AT = (220.98, 60.96)
PROJECT = "tars-io-mux"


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


def remove_symbol_instances(text: str, reference: str) -> str:
    out: list[str] = []
    i = 0
    while i < len(text):
        m = re.search(r'\n\t\(symbol\n\t\t\(lib_id "', text[i:])
        if not m:
            out.append(text[i:])
            break
        cut_from = i + m.start()
        start = cut_from + 1
        out.append(text[i:cut_from])
        depth = 0
        end = None
        for j in range(start, len(text)):
            if text[j] == "(":
                depth += 1
            elif text[j] == ")":
                depth -= 1
                if depth == 0:
                    end = j + 1
                    break
        assert end is not None
        block = text[start:end]
        if f'(property "Reference" "{reference}"' in block and "(lib_id " in block:
            i = end + (1 if end < len(text) and text[end] == "\n" else 0)
            continue
        out.append(text[cut_from:end])
        i = end
    return "".join(out)


def parse_pins(lib_file: str, name: str) -> dict[str, tuple[float, float]]:
    block = extract_symbol_block((SYM_DIR / lib_file).read_text(), name)
    pins: dict[str, tuple[float, float]] = {}
    for m in re.finditer(r'\(pin \w+ line\s+\(at ([-0-9.]+) ([-0-9.]+) ([0-9]+)\)', block):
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
    x, y = px, -py
    r = math.radians(rot)
    xr = x * math.cos(r) - y * math.sin(r)
    yr = x * math.sin(r) + y * math.cos(r)
    g = 1.27
    return (round(round((xy[0] + xr) / g) * g, 2), round(round((xy[1] + yr) / g) * g, 2))


def fmt_label(net: str, at: tuple[float, float], global_: bool) -> str:
    if global_:
        return f"""\t(global_label "{net}"
\t\t(shape input)
\t\t(at {at[0]} {at[1]} 0)
\t\t(effects
\t\t\t(font
\t\t\t\t(size 1.27 1.27)
\t\t\t)
\t\t\t(justify left)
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
    return f"""\t(label "{net}"
\t\t(at {at[0]} {at[1]} 0)
\t\t(effects
\t\t\t(font
\t\t\t\t(size 1.27 1.27)
\t\t\t)
\t\t\t(justify left bottom)
\t\t)
\t\t(uuid "{uid()}")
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
    sheet_uuid: str,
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
\t\t\t(at {xy[0] + 5.08} {xy[1] - 5.08} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
\t\t\t)
\t\t)
\t\t(property "Value" "{value}"
\t\t\t(at {xy[0] + 5.08} {xy[1] - 2.54} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(effects
\t\t\t\t(font
\t\t\t\t\t(size 1.27 1.27)
\t\t\t\t)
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
\t\t\t\t(path "/{sheet_uuid}"
\t\t\t\t\t(reference "{ref}")
\t\t\t\t\t(unit 1)
\t\t\t\t)
\t\t\t)
\t\t)
\t)
"""


def embed_lib(text: str, lib_file: str, name: str, embed_as: str) -> str:
    if f'(symbol "{embed_as}"' in text:
        return text
    block = extract_symbol_block((SYM_DIR / lib_file).read_text(), name)
    short = embed_as.split(":")[-1]
    block = block.replace(f'(symbol "{name}"', f'(symbol "{embed_as}"', 1)
    block = block.replace(f'(symbol "{name}_', f'(symbol "{short}_')
    # Indent as lib_symbols child (one extra tab vs file-top extract which starts with tab)
    # extract already has leading tab; inside lib_symbols we need another tab level? 
    # v0_1 lib entries use single tab after newline inside lib_symbols: `\n\t\t(symbol`
    # Our extract starts with `\t(symbol` — need `\t\t(symbol`
    if block.startswith("\t(symbol"):
        block = "\t" + block
    marker = "\t(lib_symbols\n"
    idx = text.find(marker)
    if idx < 0:
        raise RuntimeError("lib_symbols not found")
    insert_at = idx + len(marker)
    return text[:insert_at] + block + "\n" + text[insert_at:]


def insert_before_sheet_instances(text: str, chunk: str) -> str:
    for marker in ("\n\t(sheet_instances", "\n\t(embedded_fonts"):
        idx = text.find(marker)
        if idx >= 0:
            return text[:idx] + "\n" + chunk + text[idx:]
    return text + "\n" + chunk


def main() -> None:
    if not SRC.exists():
        raise SystemExit(f"missing {SRC}")

    text = SRC.read_text()
    sheet_uuid_m = re.search(r'\(uuid "([^"]+)"\)', text)
    assert sheet_uuid_m
    sheet_uuid = sheet_uuid_m.group(1)

    text = text.replace('(title "tars-io-mux")', '(title "tars-io-mux v0_1a")', 1)
    if "(comment 1" in text:
        text = re.sub(
            r'\(comment 1 "[^"]*"\)',
            '(comment 1 "v0_1a: ADG1408 bipolar precision 8:1 mux")',
            text,
            count=1,
        )
    else:
        text = text.replace(
            "(title_block",
            '(title_block\n\t\t(comment 1 "v0_1a: ADG1408 bipolar precision 8:1 mux")',
            1,
        )

    text = remove_symbol_instances(text, "U2")

    for lib_file, name, embed_as in [
        ("Analog_Switch.kicad_sym", "ADG1408YRUZ", "Analog_Switch:ADG1408YRUZ"),
        ("Device.kicad_sym", "C", "Device:C"),
        ("Connector.kicad_sym", "Screw_Terminal_01x03", "Connector:Screw_Terminal_01x03"),
    ]:
        # Device:C / connectors may already exist
        if embed_as.split(":")[-1] == "C" and '(symbol "Device:C"' in text:
            continue
        text = embed_lib(text, lib_file, name, embed_as)

    adg_pins = parse_pins("Analog_Switch.kicad_sym", "ADG1408YRUZ")
    c_pins = parse_pins("Device.kicad_sym", "C")
    term_pins = parse_pins("Connector.kicad_sym", "Screw_Terminal_01x03")

    chunks: list[str] = []
    chunks.append(
        fmt_symbol_instance(
            "Analog_Switch:ADG1408YRUZ",
            "U2",
            "ADG1408YRUZ",
            U2_AT,
            list(adg_pins.keys()),
            footprint="Package_SO:TSSOP-16_4.4x5mm_P0.65mm",
            datasheet="https://www.analog.com/media/en/technical-documentation/data-sheets/ADG1408_1409.pdf",
            sheet_uuid=sheet_uuid,
        )
    )

    # Named nets (labels on BOTH MCU/J3 and ADG1408 — v0_1 used unlabeled wires)
    pin_nets = {
        "1": ("MUX_A0", True),   # A0
        "16": ("MUX_A1", True),  # A1
        "15": ("MUX_A2", True),  # A2
        "2": ("MUX_EN", True),   # EN (active-HIGH; firmware V01A)
        "8": ("COM", True),      # D
        "4": ("I0", True),
        "5": ("I1", True),
        "6": ("I2", True),
        "7": ("I3", True),
        "12": ("I4", True),
        "11": ("I5", True),
        "10": ("I6", True),
        "9": ("I7", True),
        "13": ("+12V", False),
        "3": ("-12V", False),
        "14": ("GND", False),
    }
    for pin, (net, local) in pin_nets.items():
        chunks.append(fmt_label(net, pin_at(adg_pins, U2_AT, pin), global_=not local))

    # Bridge MCU GPIO and J3 COM onto the same local nets
    u1_at = (127.0, 63.5)
    stm_pins = parse_pins("MCU_ST_STM32F0.kicad_sym", "STM32F030K6Tx")
    for gpio, net in [
        ("27", "MUX_A0"),  # PB4
        ("26", "MUX_A1"),  # PB3
        ("11", "MUX_A2"),  # PA5
        ("28", "MUX_EN"),  # PB5
    ]:
        chunks.append(fmt_label(net, pin_at(stm_pins, u1_at, gpio), global_=False))

    j3_at = (254.0, 27.94)
    coax_pins = parse_pins("Connector.kicad_sym", "Conn_Coaxial")
    # pin 1 = center
    chunks.append(fmt_label("COM", pin_at(coax_pins, j3_at, "1"), global_=False))

    for ref, net, xy in [
        ("C20", "+12V", (195.58, 45.72)),
        ("C21", "-12V", (195.58, 76.2)),
    ]:
        chunks.append(
            fmt_symbol_instance(
                "Device:C",
                ref,
                "100nF",
                xy,
                ["1", "2"],
                rot=90,
                footprint="Capacitor_SMD:C_0805_2012Metric",
                sheet_uuid=sheet_uuid,
            )
        )
        chunks.append(fmt_label(net, pin_at(c_pins, xy, "1", 90), global_=True))
        chunks.append(fmt_label("GND", pin_at(c_pins, xy, "2", 90), global_=True))

    jxy = (170.18, 60.96)
    chunks.append(
        fmt_symbol_instance(
            "Connector:Screw_Terminal_01x03",
            "J9",
            "VS_PM12",
            jxy,
            list(term_pins.keys()),
            sheet_uuid=sheet_uuid,
        )
    )
    chunks.append(fmt_label("+12V", pin_at(term_pins, jxy, "1"), global_=True))
    chunks.append(fmt_label("GND", pin_at(term_pins, jxy, "2"), global_=True))
    chunks.append(fmt_label("-12V", pin_at(term_pins, jxy, "3"), global_=True))

    chunks.append(fmt_text("v0_1a ANALOG MUX: ADG1408 (8:1, +/-12V)", (165.1, 25.4), 2.0))
    chunks.append(
        fmt_text(
            "COM=J3 coax. S1..S8 map to I0..I7 on J4. I8..I15 unused on this variant.",
            (165.1, 30.48),
        )
    )
    chunks.append(
        fmt_text(
            "EN active-HIGH (build with -DIOMUX_HW_V01A). A0..A2=PB4,PB3,PA5; PA4 unused.",
            (165.1, 34.29),
        )
    )
    chunks.append(
        fmt_text(
            "Digital backbone (U1/I2C/ADC/PWM/SWD) from v0_1. PCB needs re-layout for TSSOP-16 + dual rails.",
            (165.1, 38.1),
        )
    )

    text = insert_before_sheet_instances(text, "".join(chunks))

    # J3 silk/value hint
    text = re.sub(
        r'(\(property "Reference" "J3".*?\(property "Value" ")Conn_Coaxial(")',
        r"\1COM\2",
        text,
        count=1,
        flags=re.S,
    )

    DST.write_text(text)

    base_pro = ROOT / "tars-io-mux.kicad_pro"
    data = json.loads(base_pro.read_text()) if base_pro.exists() else {"meta": {"version": 1}}
    data.setdefault("meta", {})["filename"] = "tars-io-mux.a.kicad_pro"
    data.setdefault("schematic", {})["top_level_sheets"] = [
        {
            "filename": "tars-io-mux.v0_1a.kicad_sch",
            "name": "",
            "uuid": sheet_uuid,
        }
    ]
    PRO.write_text(json.dumps(data, indent=2))
    print(f"Wrote {DST} ({DST.stat().st_size} bytes)")
    print(f"Wrote {PRO}")


if __name__ == "__main__":
    main()
