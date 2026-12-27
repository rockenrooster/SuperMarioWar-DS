# Super Mario War DS. Needs devkitARM, calico, libnds.  Usage: make [clean]
# gen/ (converted art, audio, map) is committed; tools/assets/build.py remakes it.
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Set DEVKITARM, e.g. export DEVKITARM=/opt/devkitpro/devkitARM")
endif
include $(DEVKITARM)/ds_rules

TARGET  := SuperMarioWar
BUILD   := build
SOURCES := src/sim src/net src/hw src/app gen

ifneq ($(BUILD),$(notdir $(CURDIR)))
export TOPDIR := $(CURDIR)
export OUTPUT := $(CURDIR)/$(TARGET)
export VPATH  := $(foreach d,$(SOURCES),$(CURDIR)/$(d))
export DEPSDIR := $(CURDIR)/$(BUILD)
export CPPFILES := $(notdir $(foreach d,$(SOURCES),$(wildcard $(d)/*.cpp)))

.PHONY: all clean
all:
	@mkdir -p $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds

else
ARCH     := -march=armv5te -mtune=arm946e-s
# Both consoles of a wireless match must run the same code: the id is a
# checksum of everything that goes into the ROM.
BUILD_ID := $(shell cat $(sort $(wildcard $(foreach d,$(SOURCES) src/arm7,$(TOPDIR)/$(d)/*))) | cksum | cut -d' ' -f1)
LIBDIRS  := $(LIBNDS) $(CALICO)
CXXFLAGS := -g -O2 -Wall -Wextra -std=gnu++20 -fno-rtti -fno-exceptions -ffunction-sections -fdata-sections \
            $(ARCH) -mthumb -D__NDS__ -DARM9 -I$(TOPDIR)/src -I$(TOPDIR)/gen $(foreach d,$(LIBDIRS),-isystem $(d)/include)
ASFLAGS  := -g $(ARCH) -Wa,-I$(TOPDIR)/gen
LDFLAGS   = -specs=$(CALICO)/share/ds9.specs -g $(ARCH) -mthumb -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)
LIBS     := -L$(LIBNDS)/lib -lnds9 -lcalico_ds9
LD       := $(CXX)
OFILES   := $(CPPFILES:.cpp=.o) assets.o

GAME_TITLE     := Super Mario War
GAME_SUBTITLE1 := DS port
GAME_SUBTITLE2 := supermariowar
GAME_ICON      := $(TOPDIR)/gen/icon.bmp

all: $(OUTPUT).nds
include $(TOPDIR)/mk/arm7.mk

$(OUTPUT).nds: $(OUTPUT).elf $(SMW_ARM7_ELF) $(GAME_ICON)
$(OUTPUT).elf: $(OFILES)
assets.o: $(wildcard $(TOPDIR)/gen/*.bin)
main.o: CXXFLAGS += -DBUILD_ID=$(BUILD_ID)u
main.o: $(wildcard $(foreach d,$(SOURCES),$(TOPDIR)/$(d)/*.*))
-include $(OFILES:.o=.d)
endif
