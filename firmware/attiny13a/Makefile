# tars-io-mux / ATtiny13A（PCB .a）
# 依赖：avr-gcc avr-libc avr-binutils（brew install avr-gcc avr-libc avrdude）

MCU      ?= attiny13a
F_CPU    ?= 1200000UL
TARGET   ?= tars-io-mux-attiny13a

ROOT     := $(abspath ../..)
PLAT     := $(ROOT)/platforms/attiny13a
TNB      := $(ROOT)/shared/tnb

SRCS := \
  main.c \
  board.c \
  $(PLAT)/soft_i2c_slave.c \
  $(PLAT)/tnb_slave_lite.c

BUILD := build

CC      := avr-gcc
OBJCOPY := avr-objcopy
OBJDUMP := avr-objdump
SIZE    := avr-size

CFLAGS := -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -std=gnu11 -flto \
  -Wall -Wextra -ffunction-sections -fdata-sections \
  -I. -I$(PLAT) -I$(TNB)
LDFLAGS := -mmcu=$(MCU) -Wl,--gc-sections -flto

.PHONY: all clean size flash eeprom-help

all: $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).elf size

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/$(TARGET).elf: $(SRCS) | $(BUILD)
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDFLAGS)

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: $(BUILD)/$(TARGET).elf
	$(SIZE) --mcu=$(MCU) --format=avr $<

clean:
	rm -rf $(BUILD)

# 烧录示例见 scripts/flash.sh
flash: $(BUILD)/$(TARGET).hex
	./scripts/flash.sh $(BUILD)/$(TARGET).hex

eeprom-help:
	@echo "EEPROM: [0]=board_id  [1..12]=uid[12]  [13..28]=ron_mohm[8] LE i16 (mΩ)"
	@echo "I2C RO: 0x70..0x7F = MUX_LOSS (same 16 bytes)"
	@echo "示例：./scripts/flash.sh $(BUILD)/$(TARGET).hex --board-id 3"
	@echo "      ./scripts/flash.sh $(BUILD)/$(TARGET).hex --ron-mohm 4120,4205,4188,4150,4220,4190,4175,4210"
