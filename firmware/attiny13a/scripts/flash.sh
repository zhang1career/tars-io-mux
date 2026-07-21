#!/usr/bin/env bash
# ATtiny13A 烧录：flash + EEPROM(board_id/uid/ron_mohm) + 推荐 fuse
#
# 依赖：avrdude + ISP 下载器（USBasp / Arduino-as-ISP / Atmel-ICE ISP 等）
# 注意：DAP-Link / CMSIS-DAP 不能烧 AVR，请另备 ISP。
#
# 用法：
#   ./scripts/flash.sh build/tars-io-mux-attiny13a.hex
#   ./scripts/flash.sh build/tars-io-mux-attiny13a.hex --board-id 3
#   ./scripts/flash.sh build/tars-io-mux-attiny13a.hex --board-id 3 --uid aabbccddeeff001122334455
#   ./scripts/flash.sh build/tars-io-mux-attiny13a.hex --ron-mohm 4120,4205,4188,4150,4220,4190,4175,4210
#   ./scripts/flash.sh build/tars-io-mux-attiny13a.hex --programmer usbasp
#
# EEPROM 布局见 shared/tnb/tnb_protocol.h / docs/mux-channel-cal.md
# 每次都会重写整块 EEPROM：未传 --uid / --ron-mohm 时对应区为随机 UID / 0xFF(未标定)。
#
set -euo pipefail

HEX=""
BOARD_ID="0"
UID_HEX=""
RON_MOHM=""
PROG="${AVRDUDE_PROGRAMMER:-usbasp}"
PART="t13"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --board-id) BOARD_ID="$2"; shift 2 ;;
    --uid) UID_HEX="$2"; shift 2 ;;
    --ron-mohm) RON_MOHM="$2"; shift 2 ;;
    --programmer|-c) PROG="$2"; shift 2 ;;
    --help|-h)
      sed -n '2,18p' "$0"
      exit 0
      ;;
    *)
      if [[ -z "$HEX" ]]; then HEX="$1"; shift
      else echo "unknown arg: $1" >&2; exit 1
      fi
      ;;
  esac
done

if [[ -z "$HEX" || ! -f "$HEX" ]]; then
  echo "usage: $0 <firmware.hex> [--board-id N] [--uid 24hex] [--ron-mohm 8xi16] [--programmer usbasp]" >&2
  exit 1
fi

if ! command -v avrdude >/dev/null 2>&1; then
  echo "avrdude not found. Install: brew install avrdude" >&2
  echo "Also need avr-gcc for build: brew install avr-gcc avr-libc" >&2
  exit 1
fi

# 生成 EEPROM 镜像：
#   [0]=board_id  [1..12]=uid  [13..28]=ron_mohm[8] LE i16
EE_BIN="$(mktemp -t iomux-ee.XXXXXX)"
cleanup() { rm -f "$EE_BIN"; }
trap cleanup EXIT

python3 - "$EE_BIN" "$BOARD_ID" "$UID_HEX" "$RON_MOHM" <<'PY'
import struct
import sys
import secrets

path, board_id_s, uid_hex, ron_csv = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
board_id = int(board_id_s)
data = bytearray([0xFF] * 64)
data[0] = board_id & 0x1F

if uid_hex:
    uid = bytes.fromhex(uid_hex)
    if len(uid) != 12:
        raise SystemExit("uid must be 12 bytes (24 hex chars)")
else:
    uid = secrets.token_bytes(12)
data[1:13] = uid

ron_note = "uncalibrated (0xFF)"
if ron_csv:
    parts = [p.strip() for p in ron_csv.split(",") if p.strip() != ""]
    if len(parts) != 8:
        raise SystemExit("--ron-mohm needs exactly 8 comma-separated int16 values (mΩ)")
    vals = []
    for p in parts:
        v = int(p, 0)
        if v < -32768 or v > 32767:
            raise SystemExit(f"ron_mohm out of int16 range: {v}")
        vals.append(v)
    data[13:29] = struct.pack("<8h", *vals)
    ron_note = ",".join(str(v) for v in vals)

open(path, "wb").write(data)
print(f"EEPROM: board_id={data[0]} uid={uid.hex()} ron_mohm={ron_note}")
PY

echo "==> fuse: internal 9.6MHz /8 (CKDIV8 on) → ~1.2 MHz; SPIEN on; RESET enabled"
# ATtiny13A lfuse bit7 CKDIV8: 0=÷8, 1=full speed.
#   0x7A = CKDIV8 ON  → ~1.2 MHz (USBasp can program this)
#   0xFA = CKDIV8 OFF → 9.6 MHz — ISP cannot *unprogram* CKDIV8 once set;
#          needs HVSP. Do not default to 0xFA on already-÷8 parts.
#   hfuse=0xFF → RSTDISBL unprogrammed, SPIEN=1
# Soft-I2C @ 1.2 MHz: keep Node Bus ≤ ~20–50 kHz (see TARS I2C2 ClockSpeed).
LFUSE="${ATTINY13_LFUSE:-0x7A}"
HFUSE="${ATTINY13_HFUSE:-0xFF}"

echo "==> writing flash: $HEX"
avrdude -c "$PROG" -p "$PART" -U "flash:w:${HEX}:i"

echo "==> writing eeprom"
avrdude -c "$PROG" -p "$PART" -U "eeprom:w:${EE_BIN}:r"

echo "==> writing fuses lfuse=${LFUSE} hfuse=${HFUSE}"
avrdude -c "$PROG" -p "$PART" \
  -U "lfuse:w:${LFUSE}:m" \
  -U "hfuse:w:${HFUSE}:m"

echo "done."
