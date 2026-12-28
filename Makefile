# Super Mario War DS. Needs devkitARM, calico, libnds.  Usage: make [clean]
# The game's data (builds/nitro/data.pak) comes from tools/assets/pack.py.
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Set DEVKITARM, e.g. export DEVKITARM=/opt/devkitpro/devkitARM")
endif
# ds_rules reads this
NITRO_FILES = $(TOPDIR)/builds/nitro
include $(DEVKITARM)/ds_rules

TARGET  := SuperMarioWar
BUILD   := build
# The original's code; what replaces SDL and files; the DS part
SOURCES := $(shell find game src/plat src/ds src/net src/room -type d 2>/dev/null)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export TOPDIR := $(CURDIR)
export OUTPUT := $(CURDIR)/$(TARGET)
export VPATH  := $(foreach d,$(SOURCES),$(CURDIR)/$(d))
export DEPSDIR := $(CURDIR)/$(BUILD)
export CPPFILES := $(notdir $(foreach d,$(SOURCES),$(wildcard $(d)/*.cpp)))
export SOURCE_DIRS := $(SOURCES)

.PHONY: all clean
all:
	@mkdir -p $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds

else
ARCH     := -march=armv5te -mtune=arm946e-s
# Linked consoles must run the same code on the same data.
BUILD_ID := $(shell cat $(sort $(wildcard $(foreach d,$(SOURCE_DIRS) src/arm7,$(TOPDIR)/$(d)/*.*))) $(TOPDIR)/builds/nitro/data.pak | cksum | cut -d' ' -f1)
LIBDIRS  := $(LIBNDS) $(CALICO)
# -Wno-psabi and the format warnings: the original's code
CXXFLAGS := -g -Os -std=gnu++20 -fno-exceptions -ffunction-sections -fdata-sections -ffp-contract=off -ftrivial-auto-var-init=zero -w \
            $(ARCH) -mthumb -D__NDS__ -DARM9 -DNDEBUG -DSMW_MAP_PICTURES $(EXTRA) \
            -I$(TOPDIR)/src/plat/compat -I$(TOPDIR)/src -I$(TOPDIR)/game -I$(TOPDIR)/game/common -I$(TOPDIR)/game/smw \
            $(foreach d,$(LIBDIRS),-isystem $(d)/include)
LDFLAGS   = -specs=$(CALICO)/share/ds9.specs -g $(ARCH) -mthumb -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)
LIBS     := -L$(LIBNDS)/lib -lfat -lnds9 -lcalico_ds9
LD       := $(CXX)
OFILES   := $(CPPFILES:.cpp=.o)

GAME_TITLE     := Super Mario War
GAME_SUBTITLE1 := DS port
GAME_SUBTITLE2 := supermariowar
GAME_ICON      := $(TOPDIR)/assets/icon.bmp

all: $(OUTPUT).nds
include $(TOPDIR)/mk/arm7.mk

$(OUTPUT).nds: $(OUTPUT).elf $(SMW_ARM7_ELF) $(GAME_ICON) $(TOPDIR)/builds/nitro/data.pak
$(OUTPUT).elf: $(OFILES)
# Drawing runs for every rectangle, and the sound decoder all the time: ARM code, for speed
Video.o Draw.o Audio.o world.o gfxSprite.o: CXXFLAGS := $(subst -Os,-O2,$(subst -mthumb,-marm,$(CXXFLAGS)))
Room.o: CXXFLAGS += -DBUILD_ID=$(BUILD_ID)u
Room.o: $(wildcard $(foreach d,$(SOURCE_DIRS) src/arm7,$(TOPDIR)/$(d)/*.*)) $(TOPDIR)/builds/nitro/data.pak
-include $(OFILES:.o=.d)
endif
