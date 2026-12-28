# The original's code over src/plat and src/android: the same sources as the ROM and the PC tests.
cmake_minimum_required(VERSION 3.22)
project(supermariowar CXX)
get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)

file(GLOB_RECURSE GAME CONFIGURE_DEPENDS ${ROOT}/game/*.cpp ${ROOT}/src/plat/*.cpp ${ROOT}/src/android/*.cpp ${ROOT}/src/room/*.cpp)
add_library(supermariowar SHARED ${GAME} ${ROOT}/src/net/Net.cpp ${ROOT}/src/net/Protocol.cpp)
target_include_directories(supermariowar PRIVATE ${ROOT}/src/plat/compat ${ROOT}/src ${ROOT}/game ${ROOT}/game/common ${ROOT}/game/smw)
target_compile_features(supermariowar PRIVATE cxx_std_20)
# Linked phones must compute the same: no fused multiply-add, nothing undefined
target_compile_options(supermariowar PRIVATE -O2 -fno-exceptions -ffp-contract=off -ftrivial-auto-var-init=zero -fvisibility=hidden -w -Wno-c++11-narrowing)
target_link_libraries(supermariowar PRIVATE android log aaudio GLESv3 z)
target_link_options(supermariowar PRIVATE -Wl,--gc-sections -Wl,-z,max-page-size=16384)

# Only the same code and data may play together
file(GLOB_RECURSE PARTS ${ROOT}/game/*.* ${ROOT}/src/plat/*.* ${ROOT}/src/room/*.* ${ROOT}/src/net/*.*)
list(SORT PARTS)
set(SUMS "")
foreach(PART ${PARTS} ${ROOT}/builds/android/smw.pak)
    file(SHA1 ${PART} SUM)
    string(APPEND SUMS ${SUM})
endforeach()
string(SHA1 SUM "${SUMS}")
string(SUBSTRING ${SUM} 0 8 SUM)
set_source_files_properties(${ROOT}/src/room/Room.cpp PROPERTIES COMPILE_DEFINITIONS "BUILD_ID=0x${SUM}u")
