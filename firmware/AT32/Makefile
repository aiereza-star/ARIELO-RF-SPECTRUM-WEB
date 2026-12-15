# ARIELO RF SPECTRUM WEB V2.0
# EA7JTP
#
# Compilacion AT32F415CBT7
# Toolchain validado: ARM GNU GCC 14.2.1

.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

PREFIX ?= arm-none-eabi-

CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE    := $(PREFIX)size

BUILD := build
TARGET := ARIELO_RF_SPECTRUM_01H12E

FLAGS := -mcpu=cortex-m4 \
         -mthumb \
         -mfloat-abi=soft \
         -ffunction-sections \
         -fdata-sections \
         -Os \
         -ffreestanding

WARNINGS := -Wall -Wextra -Werror

LINKER := ARIELO_AT32F415xB_FLASH.ld

OBJECTS := $(BUILD)/startup.o $(BUILD)/main.o

HEADERS := $(wildcard *.h)

.PHONY: all clean size

all: $(BUILD)/$(TARGET).bin $(BUILD)/$(TARGET).hex
	$(SIZE) $(BUILD)/$(TARGET).elf

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/startup.o: startup_at32f415.s Makefile | $(BUILD)
	$(CC) $(FLAGS) -c $< -o $@

$(BUILD)/main.o: main.c $(HEADERS) Makefile | $(BUILD)
	$(CC) $(FLAGS) $(WARNINGS) -I. -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJECTS) $(LINKER) Makefile
	$(CC) $(FLAGS) -nostdlib \
	    -Wl,--gc-sections \
	    -Wl,-Map=$(BUILD)/$(TARGET).map \
	    -T $(LINKER) \
	    $(OBJECTS) \
	    -Wl,--start-group \
	    -lc -lgcc -lm \
	    -Wl,--end-group \
	    -o $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

size: $(BUILD)/$(TARGET).elf
	$(SIZE) $<

clean:
	rm -rf -- $(BUILD)
