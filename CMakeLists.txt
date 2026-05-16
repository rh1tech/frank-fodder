#
# frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-fodder
#
# Licensed under the GNU General Public License v3.0 or later.
# See LICENSE for the full license text.
#

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2 CACHE STRING "Pico board type")
set(BOARD_VARIANT "M2" CACHE STRING "Board variant: M1 or M2")
set(CPU_SPEED "504" CACHE STRING "CPU clock in MHz: 252, 378, 504")
set(PSRAM_SPEED "166" CACHE STRING "PSRAM max frequency in MHz: 84, 100, 133, 166")
set(FLASH_SPEED "88" CACHE STRING "Flash chip max frequency in MHz")
option(USB_HID_ENABLED "Enable USB HID (disables USB serial console)" OFF)

if(CPU_SPEED GREATER_EQUAL 504)
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_65")
elseif(CPU_SPEED GREATER_EQUAL 378)
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_60")
else()
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_50")
endif()

if(BOARD_VARIANT STREQUAL "M1")
    set(SD_PIN_SCK 2)
    set(SD_PIN_MOSI 3)
    set(SD_PIN_MISO 4)
    set(SD_PIN_CS 5)
    set(HDMI_BASE_PIN 6)
    set(PS2_CLK_PIN 0)
    set(PS2_DATA_PIN 1)
    set(PS2_MOUSE_CLK_PIN 17)
    set(PS2_MOUSE_DATA_PIN 18)
    set(I2S_DATA_PIN 26)
    set(I2S_CLK_PIN 27)
else()
    set(SD_PIN_SCK 6)
    set(SD_PIN_MOSI 7)
    set(SD_PIN_MISO 4)
    set(SD_PIN_CS 5)
    set(HDMI_BASE_PIN 12)
    set(PS2_CLK_PIN 2)
    set(PS2_DATA_PIN 3)
    set(PS2_MOUSE_CLK_PIN 0)
    set(PS2_MOUSE_DATA_PIN 1)
    set(I2S_DATA_PIN 9)
    set(I2S_CLK_PIN 10)
endif()

include(pico_sdk_import.cmake)

project(frank-fodder C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Enable C++ exceptions and RTTI - game uses try/catch and dynamic_cast via shared_ptr
set(PICO_CXX_ENABLE_EXCEPTIONS 1)
set(PICO_CXX_ENABLE_RTTI 1)

file(READ "${CMAKE_CURRENT_LIST_DIR}/version.txt" FRANKFODDER_VERSION_RAW)
string(STRIP "${FRANKFODDER_VERSION_RAW}" FRANKFODDER_VERSION_RAW)
string(REGEX REPLACE "[ \t]+" ";" FRANKFODDER_VERSION_PARTS "${FRANKFODDER_VERSION_RAW}")
list(GET FRANKFODDER_VERSION_PARTS 0 FRANKFODDER_VERSION_MAJOR)
list(GET FRANKFODDER_VERSION_PARTS 1 FRANKFODDER_VERSION_MINOR)
# Zero-pad minor to two digits, e.g. "1 0" -> "1.00", "1 12" -> "1.12"
if(FRANKFODDER_VERSION_MINOR LESS 10)
    set(FRANKFODDER_VERSION "${FRANKFODDER_VERSION_MAJOR}.0${FRANKFODDER_VERSION_MINOR}")
else()
    set(FRANKFODDER_VERSION "${FRANKFODDER_VERSION_MAJOR}.${FRANKFODDER_VERSION_MINOR}")
endif()

pico_sdk_init()

# Generate gitver.hpp
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --always --dirty
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
else()
    set(GIT_VERSION "unknown")
endif()
file(WRITE "${CMAKE_CURRENT_SOURCE_DIR}/src/gitver.hpp"
    "static const char* gitversion = \"${GIT_VERSION}\";\n"
    "static const char* frankfodderVersion = \"${FRANKFODDER_VERSION}\";\n")

# Subdirectories for drivers
add_subdirectory(src/fatfs)
add_subdirectory(drivers/sdcard)
add_subdirectory(drivers/ps2)
add_subdirectory(drivers/usbhid)

add_library(drivers
    drivers/HDMI.c
    drivers/psram_init.c
    drivers/psram_allocator.c
    drivers/psram_heap.c
    drivers/dlmalloc.c
)
target_include_directories(drivers PUBLIC drivers)
target_link_libraries(drivers pico_stdlib hardware_dma hardware_pio hardware_spi)
set_source_files_properties(drivers/dlmalloc.c PROPERTIES COMPILE_DEFINITIONS
    "ONLY_MSPACES=1;HAVE_MMAP=0;HAVE_MORECORE=0;NO_MALLOC_STATS=1;USE_LOCKS=0;ABORT_ON_ASSERT_FAILURE=0;MALLOC_FAILURE_ACTION=;LACKS_SYS_MMAN_H=1;LACKS_UNISTD_H=1;LACKS_SYS_PARAM_H=1"
)
target_compile_definitions(drivers PUBLIC
    PSRAM_MAX_FREQ_MHZ=${PSRAM_SPEED}
    HDMI_BASE_PIN=${HDMI_BASE_PIN}
)

add_executable(frank-fodder-diag
    src/RP2350/diag_main.c
)

target_include_directories(frank-fodder-diag PRIVATE
    src/RP2350
    drivers
)

target_compile_definitions(frank-fodder-diag PRIVATE
    BOARD_${BOARD_VARIANT}
    PSRAM_MAX_FREQ_MHZ=${PSRAM_SPEED}
    HDMI_BASE_PIN=${HDMI_BASE_PIN}
    PICO_STDIO_USB_STDOUT_TIMEOUT_US=500000
)

target_link_libraries(frank-fodder-diag
    pico_stdlib
    hardware_clocks
    hardware_dma
    hardware_pio
    hardware_spi
    drivers
)

pico_enable_stdio_usb(frank-fodder-diag 1)
pico_enable_stdio_uart(frank-fodder-diag 0)
pico_add_extra_outputs(frank-fodder-diag)

# =====================================================================
# Game sources - Amiga platform (no SDL_mixer, no PC Sound)
# =====================================================================
set(GAME_SOURCES
    # Core engine
    src/About.cpp
    src/Briefing.cpp
    src/Camera.cpp
    src/Campaign.cpp
    src/CampaignSelect.cpp
    src/CopyProtection.cpp
    src/Debugger.cpp
    src/Event.cpp
    src/Fodder.cpp
    src/FontData.cpp
    src/GameData.cpp
    src/Graphics.cpp
    src/GUI_Element.cpp
    src/Image.cpp
    src/Intro.cpp
    src/MapData.cpp
    src/Mouse.cpp
    src/OptionsMenu.cpp
    src/Parameters.cpp
    src/Recruits.cpp
    src/ResourceMan.cpp
    src/Resources.cpp
    src/ScriptingEngine.cpp
    src/Service.cpp
    src/Sound_Null.cpp
    src/Sound.cpp
    src/Sprites.cpp
    src/SpriteSheet.cpp
    src/Squad.cpp
    src/stdafx.cpp
    src/String.cpp
    src/Surface.cpp
    src/Tiles.cpp
    src/Versions.cpp
    src/VideoMPEG.cpp
    src/Window.cpp

    # Sprites
    src/Sprites/Sprite_Civilian.cpp
    src/Sprites/Sprite_Core.cpp
    src/Sprites/Sprite_Effects.cpp
    src/Sprites/Sprite_Helicopter.cpp
    src/Sprites/Sprite_Projectiles.cpp
    src/Sprites/Sprite_Troop.cpp
    src/Sprites/Sprite_Vehicle.cpp

    # Map
    src/Map/MapData.cpp
    src/Map/MapRuntime.cpp
    src/Map/Original.cpp
    src/Map/Random.cpp

    # Structures
    src/Structures/Barracks.cpp

    # Amiga platform
    src/Amiga/dernc.cpp
    src/Amiga/Graphics_Amiga.cpp
    src/Amiga/Graphics_Amiga2.cpp
    src/Amiga/IntroData_Amiga.cpp
    src/Amiga/paula.cpp
    src/Amiga/Resource_Amiga_File.cpp
    src/Amiga/rjp1.cpp
    src/Amiga/Sound_Amiga.cpp

    # PC graphics/resource loaders (no PC sound)
    src/PC/Graphics_PC.cpp
    src/PC/IntroData_PC.cpp
    src/PC/Resource_PC_CD.cpp

    # Utils (duktape/scripting excluded on RP2350 - no JS engine needed)
    src/Utils/md5.cpp
    src/Utils/micropather.cpp
    src/Utils/SimplexIslands.cpp
    src/Utils/SimplexNoise.cpp
)

# RP2350 platform layer
set(RP2350_SOURCES
    src/RP2350/main.c
    src/RP2350/fatfs_stdio.c
    src/RP2350/fodder_rp2350.cpp
    src/RP2350/frank_fodder_welcome.cpp
    src/RP2350/new_delete.cpp
    src/RP2350/runtime_trace.c
    src/RP2350/Window_RP2350.cpp
    src/RP2350/audio_bridge.cpp
)

add_executable(frank-fodder
    ${GAME_SOURCES}
    ${RP2350_SOURCES}
)

add_subdirectory(drivers/audio)

target_include_directories(frank-fodder PRIVATE
    src
    src/RP2350
    src/fatfs
    src/Utils
    drivers
    drivers/sdcard
    drivers/ps2
    drivers/audio
)

if(USB_HID_ENABLED)
    target_include_directories(frank-fodder PRIVATE drivers/usbhid)
endif()

target_compile_definitions(frank-fodder PRIVATE
    BOARD_${BOARD_VARIANT}
    CPU_CLOCK_MHZ=${CPU_SPEED}
    CPU_VOLTAGE=${CPU_VOLTAGE}
    PSRAM_MAX_FREQ_MHZ=${PSRAM_SPEED}
    FLASH_MAX_FREQ_MHZ=${FLASH_SPEED}
    HDMI_BASE_PIN=${HDMI_BASE_PIN}
    PICO_AUDIO_I2S_DATA_PIN=${I2S_DATA_PIN}
    PICO_AUDIO_I2S_CLOCK_PIN_BASE=${I2S_CLK_PIN}
    PS2_CLK_PIN=${PS2_CLK_PIN}
    PS2_DATA_PIN=${PS2_DATA_PIN}
    PS2_MOUSE_CLK=${PS2_MOUSE_CLK_PIN}
    PS2_MOUSE_DATA=${PS2_MOUSE_DATA_PIN}
    OPENFODDER_RP2350=1
    OPENFODDER_NO_MIXER=1
    PICO_ON_DEVICE=1
    PICO_STDIO_USB_STDOUT_TIMEOUT_US=500000
    PICO_MALLOC_PANIC=0
)

target_compile_options(frank-fodder PRIVATE
    -funsigned-char
    -Wno-write-strings
    -Wno-narrowing
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-missing-field-initializers
    $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
)

target_link_options(frank-fodder PRIVATE
    -Wl,--allow-multiple-definition
)

pico_set_linker_script(frank-fodder ${CMAKE_CURRENT_SOURCE_DIR}/memmap_psram.ld)

target_link_libraries(frank-fodder
    pico_stdlib
    pico_multicore
    hardware_clocks
    hardware_spi
    hardware_dma
    hardware_pio
    hardware_pwm
    hardware_irq
    hardware_interp
    sdcard
    ps2_driver
    usbhid
    fatfs
    drivers
    audio_driver
)

# Wrap stdio/POSIX → FatFS and malloc → PSRAM allocator
target_link_options(frank-fodder PRIVATE
    -Wl,--wrap=fopen -Wl,--wrap=fclose -Wl,--wrap=fread -Wl,--wrap=fgetc
    -Wl,--wrap=fwrite -Wl,--wrap=fseek -Wl,--wrap=ftell
    -Wl,--wrap=remove -Wl,--wrap=rename
    -Wl,--wrap=open -Wl,--wrap=close -Wl,--wrap=read -Wl,--wrap=write -Wl,--wrap=lseek
    -Wl,--wrap=access -Wl,--wrap=stat -Wl,--wrap=fstat
    -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=free -Wl,--wrap=realloc
    -Wl,--wrap=panic -Wl,--wrap=abort
)

if(USB_HID_ENABLED)
    pico_enable_stdio_usb(frank-fodder 0)
    pico_enable_stdio_uart(frank-fodder 1)
else()
    pico_enable_stdio_usb(frank-fodder 1)
    pico_enable_stdio_uart(frank-fodder 0)
endif()

pico_add_extra_outputs(frank-fodder)
