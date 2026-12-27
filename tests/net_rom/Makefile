# The two-console wireless test ROM. Output goes to builds/net/net_rom.
#   make -C tests/net_rom
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

ifneq ($(NET_ROM_INNER),1)
#---------------------------------------------------------------------------------
export TOPDIR := $(abspath $(CURDIR)/../..)
export LIBPATHS := -L$(LIBNDS)/lib
BUILD := $(TOPDIR)/builds/net/net_rom
.PHONY: all clean
all:
	@mkdir -p $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile NET_ROM_INNER=1
clean:
	@rm -rf $(BUILD)
else
#---------------------------------------------------------------------------------
export OUTPUT  := $(CURDIR)/net_test
export DEPSDIR := $(CURDIR)
GAME_TITLE     := SMW net test
VPATH    := $(TOPDIR)/tests/net_rom/source $(TOPDIR)/src/net
OFILES   := main.o Net.o Link.o Protocol.o
ARCH     := -march=armv5te -mtune=arm946e-s -mthumb
CXXFLAGS := -g -Wall -Wextra -O2 -ffunction-sections -fdata-sections $(ARCH) \
            -I$(TOPDIR)/src/net -isystem $(LIBNDS)/include -DARM9 -fno-rtti -fno-exceptions -std=gnu++20
LDFLAGS   = -specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,net_test.map
LIBS     := -lnds9
LD       := $(CXX)

all: $(OUTPUT).nds
include $(TOPDIR)/mk/arm7.mk
$(OUTPUT).nds: $(OUTPUT).elf $(SMW_ARM7_ELF)
$(OUTPUT).elf: $(OFILES)
-include $(OFILES:.o=.d)
endif
