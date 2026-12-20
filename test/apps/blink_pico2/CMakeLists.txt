cmake_minimum_required(VERSION 3.13)
# the Toolbelt tests' RP2350 app: cmake -B b -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350-arm-s
# (with PICO_SDK_PATH set; the SDK 2.1.0), then b/blink.uf2
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(blink2 C CXX ASM)
pico_sdk_init()
add_executable(blink blink.c)
target_link_libraries(blink pico_stdlib)
pico_set_program_description(blink "Blinks the LED")
pico_add_extra_outputs(blink)
