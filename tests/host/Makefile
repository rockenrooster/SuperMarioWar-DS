# The game on the PC, without a screen: the same code as in the ROM over src/host.
#   make -C tests/host -j16            builds ../../builds/host/smw.exe
#   make -C tests/host -j16 SAN=1      with address and undefined behaviour checks (clang)
ROOT := ../..
comma := ,
OUT  := $(ROOT)/builds/host$(if $(SAN),-san)
GCC  := $(if $(SAN),clang++ -fsanitize=address$(comma)undefined -fno-sanitize=vptr -Wno-c++11-narrowing,g++)
# the devkitPro make drops the temporary folder that g++ needs
export TMP := $(shell cygpath -m $(abspath $(OUT)))
export TEMP := $(TMP)
SRC  := $(patsubst $(ROOT)/%,%,$(shell find $(ROOT)/game $(ROOT)/src/plat $(ROOT)/src/host -name '*.cpp'))
OBJ  := $(patsubst %.cpp,$(OUT)/%.o,$(SRC))
CXXFLAGS := -std=gnu++20 -O2 -g1 -fno-exceptions -w -ffp-contract=off -ftrivial-auto-var-init=zero -MMD -MP \
 $(if $(SAN),,-DCOUNT_HEAP) -I$(ROOT)/src/plat/compat -I$(ROOT)/src -I$(ROOT)/game -I$(ROOT)/game/common -I$(ROOT)/game/smw $(EXTRA)

$(OUT)/smw.exe: $(OBJ)
	@$(GCC) $(if $(SAN),,-static) -o $@ $(OBJ)
$(sort $(dir $(OBJ))):
	@mkdir -p $@
$(OBJ): $(OUT)/%.o: $(ROOT)/%.cpp | $(sort $(dir $(OBJ)))
	@$(GCC) $(CXXFLAGS) $(if $(SAN),-Wno-c++11-narrowing) -c $< -o $@
-include $(OBJ:.o=.d)
