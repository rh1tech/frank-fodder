# frank-fodder: Cannon Fodder (OpenFodder) on frank-sdk. See build.sh, release.sh.
cmake_minimum_required(VERSION 3.19)

# The board: every frank-sdk board with a picture (frank-sdk/boards/*.yaml)
set(FODDER_BOARDS M1 M2 NA NB FZ FN Z0 OP TW AF OL PB)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${FODDER_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(NOT FRANK_BOARD IN_LIST FODDER_BOARDS)
    message(FATAL_ERROR "frank-fodder: FRANK_BOARD must be one of ${FODDER_BOARDS}")
endif()

# frank-sdk: the submodule, or a checkout next to it while both change
set(FRANK_SDK_PATH "${CMAKE_CURRENT_LIST_DIR}/frank-sdk" CACHE PATH "frank-sdk checkout")

# The USB ports. Where the native port is the only USB host it is the
# keyboard's, mouse's and pads': no console on M1/M2/OP/PB (their UART0 pins
# are a PS/2 port), the UART on NA/NB/TW/OL. A bench build takes
# -DFRANK_CONSOLE=usb (the native port is then the console, PS/2 the
# keyboard). Z0, FN, FZ, AF keep the SDK's choice: the console on the native
# port, the host on PIO-USB.
if(NOT DEFINED FRANK_CONSOLE)
    if(FRANK_BOARD MATCHES "^(M1|M2|OP|PB)$")
        set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
    elseif(FRANK_BOARD MATCHES "^(NA|NB|TW|OL)$")
        set(FRANK_CONSOLE uart CACHE STRING "Console: usb, uart or none")
    endif()
endif()
if(NOT DEFINED FRANK_USB_HOST AND FRANK_BOARD MATCHES "^(M1|M2|OP|PB|NA|NB|TW|OL)$")
    if(FRANK_CONSOLE STREQUAL "usb")
        set(FRANK_USB_HOST none CACHE STRING "USB host: native, pio or none")
    else()
        set(FRANK_USB_HOST native CACHE STRING "USB host: native, pio or none")
    endif()
endif()

include(${FRANK_SDK_PATH}/cmake/board.cmake)

# The picture: HDMI everywhere, VGA on M1, M2, OP and PB, composite on M2,
# the one-pin composite (cvbs) on PB
set(FRANK_VIDEO_OUT "hdmi" CACHE STRING "Video output: hdmi, vga, composite or cvbs")
if(FRANK_VIDEO_OUT STREQUAL "vga" AND NOT FRANK_BOARD MATCHES "^(M1|M2|OP|PB)$")
    message(FATAL_ERROR "frank-fodder: VGA is on M1, M2, OP and PB")
endif()
if(FRANK_VIDEO_OUT STREQUAL "cvbs" AND NOT FRANK_BOARD STREQUAL "PB")
    message(FATAL_ERROR "frank-fodder: the one-pin composite (cvbs) is on PB")
endif()
if(FRANK_VIDEO_OUT STREQUAL "composite" AND NOT FRANK_BOARD STREQUAL "M2")
    message(FATAL_ERROR "frank-fodder: composite is on M2")
endif()
if(FRANK_HDMI_BACKEND STREQUAL "murm")
    message(FATAL_ERROR "frank-fodder: no murm images: its DVI has no 640x480 for the menus (the HDMI image is DVI unless the sound is on HDMI)")
endif()

# The clocks: 378 MHz at least, 504 by default. The image starts at the safe
# ones, 504 / 66 / 66 MHz (CPU / PSRAM / flash; not 378: many TVs take no HDMI from it); the settings' (504 / 126 /
# 126) are put to work at the start (src/fw/fo_cfg.c). PIO HDMI wants a
# multiple of 252: 504 only. Composite is 504 only (frank-sdk
# docs/gotchas/composite-504-only.md), the one-pin composite 501.
set(FODDER_CPU_FIXED 0)
if(FRANK_VIDEO_OUT STREQUAL "composite")
    set(CPU_SPEED 504)
    set(FODDER_CPU_FIXED 1)
elseif(FRANK_VIDEO_OUT STREQUAL "cvbs")
    set(CPU_SPEED 501)
    set(FRANK_CPU_MHZ 501)   # frank-sdk's, which takes 315 unless told
    set(FODDER_CPU_FIXED 1)
elseif(FRANK_VIDEO_OUT STREQUAL "hdmi" AND (FRANK_HDMI_BACKEND STREQUAL "pio" OR FRANK_BOARD MATCHES "^(M1|Z0)$"))
    set(CPU_SPEED 504)
    set(FODDER_CPU_FIXED 1)
else()
    set(CPU_SPEED 504)
endif()
if(CPU_SPEED GREATER_EQUAL 500)
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_60")
else()
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_50")
endif()
message(STATUS "frank-fodder: ${FRANK_BOARD}, ${FRANK_VIDEO_OUT}, ${CPU_SPEED} MHz")

# version.txt: "2 0" is 2.00
file(READ "${CMAKE_CURRENT_LIST_DIR}/version.txt" _v)
string(REGEX MATCHALL "[0-9]+" _v "${_v}")
list(GET _v 0 _major)
list(GET _v 1 _minor)
math(EXPR _minor "${_minor}")
if(_minor LESS 10)
    set(_minor "0${_minor}")
endif()
set(FRANK_VERSION "${_major}.${_minor}")

include(${FRANK_SDK_PATH}/pico_sdk_import.cmake)
project(frank-fodder C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
# the engine throws, and casts by type
set(PICO_CXX_ENABLE_EXCEPTIONS 1)
set(PICO_CXX_ENABLE_RTTI 1)
pico_sdk_init()
add_subdirectory(${FRANK_SDK_PATH} frank-sdk)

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


# the engine's own idea of its version
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/gitver.hpp.in"
    "static const char* gitversion = \"frank-fodder ${FRANK_VERSION}\";\n")
configure_file("${CMAKE_CURRENT_BINARY_DIR}/generated/gitver.hpp.in" "${CMAKE_CURRENT_BINARY_DIR}/generated/gitver.hpp" COPYONLY)

add_executable(frank-fodder ${GAME_SOURCES}
    src/fw/fo_cfg.c src/fw/fo_engine.cpp src/fw/fo_files.c src/fw/fo_input.c src/fw/fo_main.cpp src/fw/fo_mem.c
    src/fw/fo_sound.c src/fw/fo_ui.c src/fw/fo_video.c src/fw/fo_window.cpp src/fw/font6x8.c src/fw/ui_hal_pico.c
    src/ui/fodderlogo.c src/ui/fonts.c src/ui/gfx.c src/ui/ingame.c src/ui/page.c src/ui/palette.c
    src/ui/settings_ui.c src/ui/theme.c src/ui/ui_core.c src/ui/welcome.c)
target_include_directories(frank-fodder PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" src src/fw src/ui src/ui/fonts src/Utils)
target_compile_options(frank-fodder PRIVATE -O3 -funsigned-char -Wno-write-strings -Wno-narrowing -Wno-unused-variable
    -Wno-unused-but-set-variable -Wno-sign-compare -Wno-missing-field-initializers -Wno-multichar
    $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>)

# AF has no SRAM for the CRT look's tables
set(FODDER_CRT 1)
if(FRANK_BOARD STREQUAL "AF")
    set(FODDER_CRT 0)
endif()
target_compile_definitions(frank-fodder PRIVATE
    OPENFODDER_RP2350=1
    OPENFODDER_NO_MIXER=1
    FRANK_VERSION="${FRANK_VERSION}"
    PICO_ON_DEVICE=1
    PICO_MALLOC_PANIC=0
    PICO_CORE1_STACK_SIZE=0
    FRANK_CPU_MHZ=${CPU_SPEED}
    FRANK_VREG=${CPU_VOLTAGE}
    FRANK_PSRAM_MHZ=66
    FRANK_FLASH_MHZ=66
    FODDER_CPU_FIXED=${FODDER_CPU_FIXED}
    FRANK_AUDIO_RING=2048
    FRANK_HDMI_AUDIO_RING=2048
    FRANK_CORE1_STACK=4096      # the picture's interrupt and the sound
    FRANK_VIDEO_CRT=${FODDER_CRT}
    FRANK_CONSOLE_LINE=128)
target_link_libraries(frank-fodder
    pico_stdlib pico_multicore pico_sync hardware_clocks hardware_dma hardware_pio hardware_irq hardware_interp
    hardware_exception hardware_flash frank_video frank_audio frank_storage frank_input)

set(FODDER_OUT_NAME ${FRANK_VIDEO_OUT})
if(FRANK_VIDEO_OUT STREQUAL "vga" AND FRANK_VGA_BACKEND STREQUAL "pio")
    set(FODDER_OUT_NAME vgapio)
endif()
frank_firmware(frank-fodder NAME fodder_${FODDER_OUT_NAME})
frank_linker_script(frank-fodder STACK_KB 16)
target_link_options(frank-fodder PRIVATE -Wl,-Map=frank-fodder.map -Wl,--gc-sections
    -Wl,--wrap=frank_reboot_clean)   # src/fw/fo_cfg.c: a restart asked for is no failed start
