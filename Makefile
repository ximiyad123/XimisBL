# Ximi's Bootloader - AArch64 UEFI build (needs clang and lld)
CC      := clang
BUILD   := build
OUT     := $(BUILD)/BOOTAA64.EFI
SRCS    := $(wildcard src/*.c)
OBJS    := $(patsubst src/%.c,$(BUILD)/obj/%.o,$(SRCS))
TARGET  := --target=aarch64-unknown-windows
CFLAGS  := $(TARGET) -std=c11 -O2 -Wall -Wextra -ffreestanding -fshort-wchar \
           -fno-builtin -fno-stack-protector -fno-math-errno \
           -mstack-probe-size=1048576 -DXIMI_FREESTANDING -Iinclude -Isrc
LDFLAGS := $(TARGET) -nostdlib -fuse-ld=lld -Wl,-entry:efi_main \
           -Wl,-subsystem:efi_application

all: $(OUT)

$(BUILD)/obj/%.o: src/%.c $(wildcard include/*.h src/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT): $(OBJS)
	$(CC) $(LDFLAGS) $^ -o $@

# Ready-to-copy EFI system partition layout
esp: $(OUT)
	@mkdir -p $(BUILD)/esp/EFI/BOOT $(BUILD)/esp/XimisBL/autoboot
	cp $(OUT) $(BUILD)/esp/EFI/BOOT/BOOTAA64.EFI
	cp config/config.ini config/entries.ini $(BUILD)/esp/XimisBL/

clean:
	rm -rf $(BUILD)/obj $(BUILD)/esp $(OUT)

.PHONY: all esp clean
