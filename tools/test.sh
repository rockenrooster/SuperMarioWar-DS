#!/bin/sh
# Desktop tests: the match rules and the wireless protocol. Needs a host g++ on
# PATH. Undefined behaviour traps.
set -e
cd "$(dirname "$0")/.." && mkdir -p builds
F="-std=c++20 -O1 -Wall -Wextra -fsanitize=undefined -fsanitize-undefined-trap-on-error"
g++ $F -Isrc -Igen tests/sim/main.cpp src/sim/Sim.cpp src/app/Ai.cpp -o builds/simtest.exe
./builds/simtest.exe
g++ $F -fno-exceptions -Isrc/net tests/net_host/net_host_test.cpp src/net/Protocol.cpp -o builds/nettest.exe
./builds/nettest.exe
