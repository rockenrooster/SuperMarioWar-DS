# Desktop test of the wireless protocol. From the project root:
#   make -f tests/net_host/Makefile
CXX      ?= g++
ifeq ($(origin CXX),default)
CXX      := g++
endif
OUT      := builds/net
EXE      := $(OUT)/net_host_test.exe
# An MSYS make hands g++ no usable temp folder.
export TMP := $(OUT)
export TEMP := $(OUT)

.PHONY: run
run: $(EXE)
	$(EXE)

$(EXE): tests/net_host/net_host_test.cpp src/net/Protocol.cpp src/net/Protocol.hpp src/net/Net.hpp
	mkdir -p $(OUT)
	$(CXX) -std=c++20 -O2 -Wall -Wextra -fno-exceptions -static -Isrc/net tests/net_host/net_host_test.cpp src/net/Protocol.cpp -o $@
