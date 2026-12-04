# HDMI audio test for a Pico 2: see README.md.
#   cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk && cmake --build build
# For a Pico 2 W add -DPICO_BOARD=pico2_w.
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2 CACHE STRING "the board")
include(pico_sdk_import.cmake)
project(hdmi_audio_test C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

# The switches the README's "If it does not work" names, without editing a file:
#   -DEXTRA_DEFINES="HDMI_AIF_STREAM_HEADER=0"   or   "SCANOUT_EXPANDER_DOUBLES=0"   (a ; between two)
set(EXTRA_DEFINES "" CACHE STRING "more compile definitions for the test")

# One program at two system clocks: 120 MHz, inside the RP2350's rating, and 240 MHz,
# outside it.  They differ in SYS_MHZ and nothing else.  With `usb`, a keyboard and a mouse
# on two USB host ports made with PIO as well.
set(TEST_SOURCES src/main.c src/scanout.c src/hdmi_line.c src/hdmi_packet.c)
function(add_variant name mhz usb)
    add_executable(${name} ${TEST_SOURCES})
    target_include_directories(${name} PRIVATE src)
    target_compile_definitions(${name} PRIVATE SYS_MHZ=${mhz} PICO_CORE1_STACK_SIZE=4096 ${EXTRA_DEFINES})
    target_link_libraries(${name} pico_stdlib pico_multicore
        hardware_dma hardware_pll hardware_clocks hardware_vreg)
    # Everything runs from RAM: no flash access once started, so no flash timing to set
    # for the faster clock and no cache miss in the handler.
    pico_set_binary_type(${name} copy_to_ram)
    pico_enable_stdio_uart(${name} 1)
    if (usb)
        target_sources(${name} PRIVATE src/usb_input.c)
        target_include_directories(${name} PRIVATE src/usb)      # tusb_config.h
        target_compile_definitions(${name} PRIVATE WITH_USB=1)
        target_link_libraries(${name} tinyusb_host tinyusb_pico_pio_usb)
        # The chip's own USB port is left alone, so the text goes to the UART only.
        pico_enable_stdio_usb(${name} 0)
        set_source_files_properties(${TEST_SOURCES} src/usb_input.c PROPERTIES
            COMPILE_OPTIONS "-O2;-Wall;-Wextra;-Wno-unused-parameter")
        target_compile_options(${name} PRIVATE -O2)
    else()
        target_compile_options(${name} PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
        pico_enable_stdio_usb(${name} 1)
    endif()
    pico_add_extra_outputs(${name})
endfunction()

add_variant(hdmi_audio_test_120 120 OFF)
add_variant(hdmi_audio_test_240 240 OFF)

# The USB programs need Pico-PIO-USB, which is not part of the SDK:
#   git clone https://github.com/sekigon-gonnoc/Pico-PIO-USB
#   (built here at fe9133f, version 0.6.1, the one TinyUSB 0.18 in SDK 2.3.1 names)
#   cmake ... -DPICO_PIO_USB_PATH=/path/to/Pico-PIO-USB
if (TARGET tinyusb_pico_pio_usb)
    add_variant(hdmi_audio_test_usb_120 120 ON)
    add_variant(hdmi_audio_test_usb_240 240 ON)
else()
    message(STATUS "hdmi-audio-test: no PICO_PIO_USB_PATH, so the USB programs are not built")
endif()
