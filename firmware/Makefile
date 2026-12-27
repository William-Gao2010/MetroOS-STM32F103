TARGET = sensor_monitor
BUILD_DIR = build

GCC_DIR ?= C:/ST/STM32CubeIDE_1.13.1/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.11.3.rel1.win32_1.1.0.202305231506/tools/bin
CC      = "$(GCC_DIR)/arm-none-eabi-gcc.exe"
OBJCOPY = "$(GCC_DIR)/arm-none-eabi-objcopy.exe"
SIZE    = "$(GCC_DIR)/arm-none-eabi-size.exe"

CFLAGS  = -mcpu=cortex-m3 -mthumb -Os -Wall -Wextra -ffunction-sections -fdata-sections -fno-tree-loop-distribute-patterns -g
LDFLAGS = -mcpu=cortex-m3 -mthumb -Tstm32f103ze.ld -nostartfiles -nostdlib -Wl,--gc-sections

all: $(BUILD_DIR)/$(TARGET).bin

$(BUILD_DIR):
	mkdir $(BUILD_DIR)

$(BUILD_DIR)/$(TARGET).elf: src/main.c src/oled.c src/oled.h src/tftlcd.c src/tftlcd.h src/metro_os.c src/metro_apps.c src/metro_apps.h src/mapp.h src/touch.c src/touch.h startup_stm32f103xe.s stm32f103ze.ld | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) startup_stm32f103xe.s src/main.c src/oled.c src/tftlcd.c src/metro_os.c src/metro_apps.c src/touch.c -o $@
	$(SIZE) $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

clean:
	if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)
