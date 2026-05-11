#
# frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-fodder
#
# Licensed under the GNU General Public License v3.0 or later.
# See LICENSE for the full license text.
#

# PS/2 Unified Driver
# Uses PIO for both keyboard and mouse with separate state machines

add_library(ps2_driver STATIC
    ${CMAKE_CURRENT_LIST_DIR}/ps2.c
    ${CMAKE_CURRENT_LIST_DIR}/ps2kbd_wrapper.c
)

pico_generate_pio_header(ps2_driver ${CMAKE_CURRENT_LIST_DIR}/ps2.pio)

target_include_directories(ps2_driver PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_SOURCE_DIR}/src/RP2350
)

target_link_libraries(ps2_driver PUBLIC
    pico_stdlib
    hardware_pio
    hardware_gpio
    hardware_clocks
    hardware_irq
    hardware_sync
)

if(USB_HID_ENABLED)
    target_compile_definitions(ps2_driver PRIVATE USB_HID_ENABLED=1)
endif()
