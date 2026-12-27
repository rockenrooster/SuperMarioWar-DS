# Our ARM7 binary (src/arm7): include this in the inner (build directory) make,
# after ds_rules, with TOPDIR set to the project root. It defines SMW_ARM7_ELF
# and points ds_rules' ndstool line at it; the including Makefile still has to
# make its .nds depend on $(SMW_ARM7_ELF). It never sets the default goal.
SMW7_SAVED_GOAL := $(.DEFAULT_GOAL)

SMW_ARM7_ELF := $(CURDIR)/smw-arm7.elf
_ARM7_ELF    := -7 $(SMW_ARM7_ELF)

SMW7_SRC   := $(wildcard $(TOPDIR)/src/arm7/*.c)
SMW7_OBJ   := $(patsubst %.c,smw7-%.o,$(notdir $(SMW7_SRC)))
SMW7_ARCH  := -march=armv4t -mtune=arm7tdmi -mthumb
SMW7_FLAGS := $(SMW7_ARCH) -g -Os -Wall -Wextra -std=gnu17 \
	-ffunction-sections -fdata-sections -DARM7 -D__NDS__ \
	-I$(TOPDIR)/src/net -I$(CALICO)/include

$(SMW7_OBJ): smw7-%.o: $(TOPDIR)/src/arm7/%.c $(TOPDIR)/mk/arm7.mk
	$(SILENTMSG) arm7 $(notdir $<)
	$(SILENTCMD)$(DEVKITARM)/bin/arm-none-eabi-gcc $(SMW7_FLAGS) -MMD -MP -MF $(@:.o=.d) -c $< -o $@

# net7_mwl_rx.c defines every public function of calico's mwl_rx.o, so that
# archive member (whose drain can deadlock on real radio traffic) stays out;
# the check fails the build if a calico update ever pulls it back in.
$(SMW_ARM7_ELF): $(SMW7_OBJ)
	$(SILENTMSG) linking $(notdir $@)
	$(SILENTCMD)$(DEVKITARM)/bin/arm-none-eabi-gcc $(SMW7_ARCH) -g -specs=$(CALICO)/share/ds7.specs \
		-Wl,-Map,smw-arm7.map $(SMW7_OBJ) -L$(CALICO)/lib -lcalico_ds7 -o $@
	$(SILENTCMD)if grep -q '(mwl_rx\.o)' smw-arm7.map; then \
		echo "error: calico's mwl_rx.o was linked into the ARM7"; rm -f $@; exit 1; fi

-include $(SMW7_OBJ:.o=.d)

.DEFAULT_GOAL := $(SMW7_SAVED_GOAL)
