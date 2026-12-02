# Config Options
# DEBUG=1

# PROFILE=1 (with DEBUG=1): cycle counts of the audio path in the log, see src/core/profile.h
# FAST_MATH=0

ifeq ($(DEBUG), 1)
C_DEFS += -DINFS_LOG=1
endif

ifeq ($(PROFILE), 1)
C_DEFS += -DPROFILE=1
endif

USE_FATFS = 1

# Project Name
TARGET = spotykach

CPP_STANDARD = -std=c++17

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP
CMSIS_DSP_SRC_DIR = ${LIBDAISY_DIR}/Drivers/CMSIS-DSP/Source

# Daisy Bootloader - SRAM Linkage
APP_TYPE = BOOT_SRAM
LDSCRIPT = alt_sram.lds
BOOT_BIN = bootloader-spotykach-v2.bin

# lib/usb-transfer: the shared USB transfer protocol (submodule), see src/transfer/
USB_TRANSFER_DIR = lib/usb-transfer/cpp

C_INCLUDES = -Isrc/ -Ilib/ -I$(USB_TRANSFER_DIR) \
	-I$(LIBDAISY_DIR)/Middlewares/Patched/ST/STM32_USB_Device_Library/Class/CDC/Inc
# libDaisy reads C_USER_FLAGS (C and C++). FAST_MATH=0 builds without, to compare.
ifneq ($(FAST_MATH), 0)
C_USER_FLAGS += -ffast-math -funroll-loops
endif
C_DEFS += -DINFS_LOG_TARGET=daisy::LOGGER_EXTERNAL

# Bare-metal firmware has no OS loader enforcing W^X on ELF program
# headers, so the RWX LOAD segment warning (binutils >= 2.39) is cosmetic.
LDFLAGS += -Wl,--no-warn-rwx-segments

CPP_SOURCES = \
	main.cpp \
	app.cpp \
	$(wildcard src/core/*.cpp) \
	$(wildcard src/core/fx/*.cpp) \
	$(wildcard src/hw/*.cpp) \
	$(wildcard src/ui/*.cpp) \
	$(wildcard src/memory/*.cpp) \
	$(wildcard src/transfer/*.cpp) \
	$(wildcard $(USB_TRANSFER_DIR)/usb_transfer/*.cpp)

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

libs:
	cd $(LIBDAISY_DIR) && $(MAKE)
	cd $(DAISYSP_DIR) && $(MAKE)

clean-libs:
	cd $(LIBDAISY_DIR) && $(MAKE) clean
	cd $(DAISYSP_DIR) && $(MAKE) clean

# Golden-render test of the grain engine, on the computer (see tools/render_grains.cpp)
test:
	$(MAKE) -C tools test

.PHONY: test
