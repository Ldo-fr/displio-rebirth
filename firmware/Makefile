CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
CFLAGS  = -mcpu=cortex-m3 -mthumb -Os -ffreestanding -nostdlib -Wall -Wextra \
          -ffunction-sections -fdata-sections -fno-common
BUILD   = ../build/firmware

# Firmware version shown on the boot screen and reported by GET /status. Defaults to the nearest git tag
# (e.g. "1.3.0", or "1.3.0-2-gabc1234-dirty" between releases); the release
# workflow passes the tag it is about to create: make FW_VERSION=1.4.0
FW_VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null | sed 's/^v//')
ifeq ($(strip $(FW_VERSION)),)
FW_VERSION := dev
endif
CFLAGS += -DFW_VERSION='"$(FW_VERSION)"'
SRCS    = startup.c usb_hid.c epd.c bus_scan.c sensors.c cc3000.c wifi_cfg.c http_api.c ui.c main.c

all: $(BUILD)/displio-fw.bin

.PHONY: all clean FORCE
FORCE:

# Rewritten only when FW_VERSION changes, so a new version forces a relink.
$(BUILD)/version.stamp: FORCE
	@mkdir -p $(BUILD)
	@echo '$(FW_VERSION)' | cmp -s - $@ || echo '$(FW_VERSION)' > $@

$(BUILD)/displio-fw.elf: $(SRCS) stm32f103.h usb_hid.h epd.h bus_scan.h sensors.h cc3000.h wifi_cfg.h http_api.h ui.h version.h link.ld $(BUILD)/version.stamp
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -T link.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/displio-fw.map -o $@ $(SRCS)

$(BUILD)/displio-fw.bin: $(BUILD)/displio-fw.elf
	$(OBJCOPY) -O binary $< $@
	$(SIZE) $<

clean:
	rm -rf $(BUILD)
