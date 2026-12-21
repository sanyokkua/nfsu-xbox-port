cmake_minimum_required(VERSION 3.20)

# ============================================================================
# Need for Speed: Underground 2 (Xbox, NTSC-U) - Static Recompilation
#
# Host: macOS (Metal).
# ============================================================================

project(nfsu2_recomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/xboxrecomp" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")

# The lifted code is ~100 MB of C generated from the retail XBE. It is never
# committed; point this at wherever tools.recomp --gen-dir wrote it.
set(NFSU2_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/recomp/gen" CACHE PATH
    "Directory holding the tools.recomp output (recomp_*.c, recomp_funcs.h)")

if(NOT EXISTS "${NFSU2_GEN_DIR}/recomp_funcs.h")
    message(FATAL_ERROR "No generated code in ${NFSU2_GEN_DIR}. Run tools.recomp "
                        "with --gen-dir, or pass -DNFSU2_GEN_DIR=<dir>.")
endif()

# Apple: the native Metal renderer (nv2a_metal, written for this port).
if(APPLE)
    option(NFSU2_METAL "Build the Metal renderer" ON)
else()
    set(NFSU2_METAL OFF)
endif()
set(XBOXRECOMP_METAL ${NFSU2_METAL} CACHE BOOL "" FORCE)
if(NOT NFSU2_METAL)
    message(FATAL_ERROR "The Metal renderer is the only one: build on macOS with -DNFSU2_METAL=ON.")
endif()

# macOS: the pads and the keyboard go through the porting kit's input map (overlay/), not through xinput_device.c's SDL code.
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(XBOXRECOMP_KIT_INPUT ON CACHE BOOL "" FORCE)
endif()
add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)

file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "${NFSU2_GEN_DIR}/*.c")

set(GAME_SOURCES
    src/nfsu1_main.c
    src/nfsu1_host.c
    src/nfsu1_logic.c
    src/nfsu1_options_game.c
    src/nfsu1_hooks.c
    src/nfsu1_steplock.c
)

if(WIN32)
    add_executable(${PROJECT_NAME} WIN32 ${GAME_SOURCES} ${RECOMP_GEN_SOURCES})
else()
    add_executable(${PROJECT_NAME} ${GAME_SOURCES} ${RECOMP_GEN_SOURCES})
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE xboxrecomp)

# AppKit owns the main thread: window and events there, the title on its own
# thread (src/apple/mac_main.c, our own Mac host).
if(APPLE)
    enable_language(OBJC)
    enable_language(CXX)
    enable_language(OBJCXX)
    target_sources(${PROJECT_NAME} PRIVATE src/apple/mac_main.c src/apple/mac_perf.m src/apple/host_calc.c
                                           src/overlay/nfsu1_pad.cpp src/apple/apple_window.m
                                           src/apple/apple_menu.m src/apple/apple_player.c src/apple/paths_ini.c)
    set_source_files_properties(src/apple/apple_window.m src/apple/apple_menu.m src/apple/mac_perf.m
                                PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set_source_files_properties(src/apple/mac_main.c src/apple/mac_perf.m
                                PROPERTIES INCLUDE_DIRECTORIES "${XBOXRECOMP_DIR}/src/apu;${XBOXRECOMP_DIR}/src")
    target_link_libraries(${PROJECT_NAME} PRIVATE "-framework Foundation" "-framework CoreGraphics"
                          "-framework CoreText" "-framework AppKit")

    # The settings overlay (../overlay, the porting kit's: Dear ImGui 1.92.9 MIT, Roboto Apache-2.0, our own code MIT)
    # on Metal and SDL2, with this port's table (src/overlay/nfsu1_options.cpp).
    set(PORT_VERSION "dev")
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../VERSION)
        file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../VERSION PORT_VERSION LIMIT_COUNT 1)
    endif()
    execute_process(COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR} rev-parse --short HEAD
                    OUTPUT_VARIABLE PORT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT PORT_COMMIT)
        set(PORT_COMMIT "local")
    endif()
    set(OVERLAY_BACKEND metal)
    set(OVERLAY_SDL 2)
    set(OVERLAY_TARGET ${PROJECT_NAME})
    set(OVERLAY_OPTIONS_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/overlay/nfsu1_options.cpp)
    set(OVERLAY_PORT_VERSION ${PORT_VERSION})
    set(OVERLAY_BUILD_TESTS ON)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../overlay/overlay.cmake)
    target_compile_definitions(${PROJECT_NAME} PRIVATE OVERLAY_PREFIX="NFSU1")
    # The Resolution Scale cap: the highest step measured smooth in a race on an M1 Pro (docs/settings-audit.md,
    # "Resolution Scale cap"), at the game's own 30 fps (the first-run step) and with the 60 fps tweak (the help).
    set(GAME_SCALE_SMOOTH_MAX 0)
    set(GAME_SCALE_SMOOTH_MAX_60 0)
    set(NFSU1_SCALE_CAPS "GAME_SCALE_SMOOTH_MAX=${GAME_SCALE_SMOOTH_MAX};GAME_SCALE_SMOOTH_MAX_60=${GAME_SCALE_SMOOTH_MAX_60}")
    set_source_files_properties(src/overlay/nfsu1_options.cpp PROPERTIES COMPILE_DEFINITIONS
                                "NFSU2_PORT_VERSION=\"${PORT_VERSION}\";NFSU2_PORT_COMMIT=\"${PORT_COMMIT}\";${NFSU1_SCALE_CAPS}")
    # This port's table against the kit's rules (the overlay's own tests are added by overlay.cmake).
    add_executable(nfsu1_table_test tests/nfsu1_table_test.cpp src/overlay/nfsu1_options.cpp ${OVERLAY_CORE_SOURCES})
    target_include_directories(nfsu1_table_test PRIVATE ${OVERLAY_DIR})
    target_compile_definitions(nfsu1_table_test PRIVATE OVERLAY_PREFIX="NFSU1" ${NFSU1_SCALE_CAPS})
    target_compile_features(nfsu1_table_test PRIVATE cxx_std_17)
    add_test(NAME nfsu1_table COMMAND nfsu1_table_test)
    # What the game reads from a pad or the keyboard against the SDL code it replaced (every stick and trigger value).
    add_executable(nfsu1_pad_test tests/nfsu1_pad_test.cpp src/overlay/nfsu1_pad.cpp src/overlay/nfsu1_options.cpp
                                  ${OVERLAY_CORE_SOURCES})
    target_include_directories(nfsu1_pad_test PRIVATE ${OVERLAY_DIR} ${XBOXRECOMP_DIR}/src ${XBOXRECOMP_DIR}/src/input)
    target_compile_definitions(nfsu1_pad_test PRIVATE OVERLAY_PREFIX="NFSU1")
    target_compile_features(nfsu1_pad_test PRIVATE cxx_std_17)
    add_test(NAME nfsu1_pad COMMAND nfsu1_pad_test)
    # Keys are physical keys (scancodes), not the letters of a layout.
    add_executable(nfsu1_key_test tests/nfsu1_key_test.cpp src/overlay/nfsu1_options.cpp ${OVERLAY_CORE_SOURCES}
                                  ${OVERLAY_DIR}/sdl/overlay_sdl2.cpp)
    target_include_directories(nfsu1_key_test PRIVATE ${OVERLAY_DIR})
    target_compile_definitions(nfsu1_key_test PRIVATE OVERLAY_PREFIX="NFSU1")
    target_compile_features(nfsu1_key_test PRIVATE cxx_std_17)
    find_package(SDL2 REQUIRED)
    target_link_libraries(nfsu1_key_test PRIVATE SDL2::SDL2)
    add_test(NAME nfsu1_key COMMAND nfsu1_key_test)
    # The game files' own logic: save scan, timer watchdog, HUD rule, and the options rows' file and steps.
    add_executable(nfsu1_logic_test tests/nfsu1_logic_test.c src/nfsu1_logic.c)
    target_include_directories(nfsu1_logic_test PRIVATE src)
    target_link_libraries(nfsu1_logic_test PRIVATE m)
    add_test(NAME nfsu1_logic COMMAND nfsu1_logic_test)
    add_executable(nfsu1_options_test tests/nfsu1_options_test.c)
    target_include_directories(nfsu1_options_test PRIVATE src)
    target_link_libraries(nfsu1_options_test PRIVATE m)
    add_test(NAME nfsu1_options COMMAND nfsu1_options_test)
endif()

if(NFSU2_METAL)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NFSU2_METAL=1)
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${NFSU2_GEN_DIR}
    ${XBOXRECOMP_DIR}/include
)

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        d3d11 dxgi dxguid xinput winmm dbghelp)
    if(MSVC)
        target_link_options(${PROJECT_NAME} PRIVATE /LARGEADDRESSAWARE)
        target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
    endif()
else()
    # The generated chunks are huge straight-line functions; -O1 keeps GCC's
    # memory and time per chunk sane while still allocating registers. Apple
    # arm64 gets -O2.
    if(APPLE)
        set(NFSU2_GEN_OPT "-O2" CACHE STRING "Optimisation for the lifted code")
    else()
        set(NFSU2_GEN_OPT "-O1" CACHE STRING "Optimisation for the lifted code")
    endif()
    # NFSU2_LTO: link-time optimisation of the lifted code and its manual
    # overrides, so lifted callers inline each other and the native leaves
    # (_ftol2, ...). The runtime and renderers are compiled as usual.
    # NFSU2_LTO_JOBS parallel LTRANS jobs (memory: ~1-2 GB each).
    option(NFSU2_LTO "Link-time optimisation of the lifted code" OFF)
    set(NFSU2_LTO_JOBS "4" CACHE STRING "Parallel LTO link jobs")
    # -ffp-contract=off: x86 rounds every SSE mul and add; GCC on AArch64
    # fuses a*b+c into fmadd by default, so arm64 computed different floats
    # from the same guest code.
    set(NFSU2_GEN_FLAGS "${NFSU2_GEN_OPT};-w;-fno-strict-aliasing;-fwrapv;-ffp-contract=off")
    if(NFSU2_LTO)
        list(APPEND NFSU2_GEN_FLAGS "-flto=auto")
        set_property(SOURCE src/nfsu1_hooks.c APPEND PROPERTY
            COMPILE_OPTIONS "-flto=auto;-fno-strict-aliasing;-fwrapv;-ffp-contract=off")
        target_link_options(${PROJECT_NAME} PRIVATE
            "-flto=${NFSU2_LTO_JOBS}" "-flto-partition=balanced" ${NFSU2_GEN_OPT})
    endif()
    set_source_files_properties(${RECOMP_GEN_SOURCES} PROPERTIES
        COMPILE_OPTIONS "${NFSU2_GEN_FLAGS}")
    target_link_libraries(${PROJECT_NAME} PRIVATE m)
endif()

# Unit tests (ctest): the save-folder path rules of kernel_path.c and the paths.ini parser.
if(APPLE)
    enable_testing()
    add_executable(test_kernel_path tests/test_kernel_path.c ${XBOXRECOMP_DIR}/src/kernel/kernel_path.c)
    target_include_directories(test_kernel_path PRIVATE ${XBOXRECOMP_DIR}/src/kernel ${XBOXRECOMP_DIR}/src)
    target_link_libraries(test_kernel_path PRIVATE platform)
    add_executable(test_paths_ini tests/test_paths_ini.c src/apple/paths_ini.c)
    target_include_directories(test_paths_ini PRIVATE src)
    add_executable(test_vblank_sched tests/test_vblank_sched.c)
    target_include_directories(test_vblank_sched PRIVATE ${XBOXRECOMP_DIR}/src)
    add_executable(test_quit_wait tests/test_quit_wait.c ${XBOXRECOMP_DIR}/src/kernel/kernel_file_activity.c)
    target_include_directories(test_quit_wait PRIVATE ${XBOXRECOMP_DIR}/src/kernel)
    add_test(NAME quit_wait COMMAND test_quit_wait)
    # The Mac host's pure parts and the thread QoS map.
    add_executable(test_host_calc tests/test_host_calc.c src/apple/host_calc.c)
    target_include_directories(test_host_calc PRIVATE src)
    add_test(NAME host_calc COMMAND test_host_calc)
    add_executable(test_darwin_qos tests/test_darwin_qos.c)
    target_link_libraries(test_darwin_qos PRIVATE platform)
    add_test(NAME darwin_qos COMMAND test_darwin_qos)
    add_test(NAME vblank_sched COMMAND test_vblank_sched)
    add_executable(test_mtl_pace tests/test_mtl_pace.c ${XBOXRECOMP_DIR}/src/nv2a_metal/mtl_pace.c)
    target_include_directories(test_mtl_pace PRIVATE ${XBOXRECOMP_DIR}/src)
    add_test(NAME mtl_pace COMMAND test_mtl_pace)
    add_test(NAME kernel_path COMMAND test_kernel_path)
    add_test(NAME paths_ini COMMAND test_paths_ini)
    # The USB pad model's pure parts: reports, the pad script, bus addresses, the done queue.
    add_executable(test_usb_pad tests/test_usb_pad.c ${XBOXRECOMP_DIR}/src/usb/usb_pad_core.c
                   ${XBOXRECOMP_DIR}/src/usb/ohci_core.c)
    target_include_directories(test_usb_pad PRIVATE ${XBOXRECOMP_DIR}/src)
    add_test(NAME usb_pad COMMAND test_usb_pad)
    # win32_compat: handle registry, PulseEvent and waiter count, delete on close, InterlockedOr/And, GetThreadId.
    add_executable(test_win32_compat tests/test_win32_compat.c)
    target_link_libraries(test_win32_compat PRIVATE platform)
    add_test(NAME win32_compat COMMAND test_win32_compat)
    # Guest kernel (own code): the guest ticket lock, dispatch lock, kernel depth, thread table, deferred start;
    # and the timer table, vblank hold, contiguous arena and device bus.
    add_executable(test_guest_sched tests/test_guest_sched.c ${XBOXRECOMP_DIR}/src/kernel/guest_sched.c)
    target_include_directories(test_guest_sched PRIVATE ${XBOXRECOMP_DIR}/src/kernel ${XBOXRECOMP_DIR}/src)
    target_link_libraries(test_guest_sched PRIVATE platform)
    add_test(NAME guest_sched COMMAND test_guest_sched)
    add_executable(test_kernel_parts tests/test_kernel_parts.c ${XBOXRECOMP_DIR}/src/kernel/contig_arena.c
        ${XBOXRECOMP_DIR}/src/kernel/xbox_devbus.c ${XBOXRECOMP_DIR}/src/kernel/guest_vmem.c
        ${XBOXRECOMP_DIR}/src/kernel/video_gamma.c)
    target_include_directories(test_kernel_parts PRIVATE ${XBOXRECOMP_DIR}/src/kernel ${XBOXRECOMP_DIR}/src)
    target_link_libraries(test_kernel_parts PRIVATE platform)
    add_test(NAME kernel_parts COMMAND test_kernel_parts)
    # The NV2A -> MSL translator, run on the GPU (skips itself without a Metal device).
    add_executable(test_mtl_translate tests/test_mtl_translate.m ${XBOXRECOMP_DIR}/src/nv2a_metal/mtl_translate.c)
    target_include_directories(test_mtl_translate PRIVATE ${XBOXRECOMP_DIR}/src)
    set_source_files_properties(tests/test_mtl_translate.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(test_mtl_translate PRIVATE "-framework Metal" "-framework Foundation")
    add_test(NAME mtl_translate COMMAND test_mtl_translate)
    add_executable(test_mtl_cachefile tests/test_mtl_cachefile.c ${XBOXRECOMP_DIR}/src/nv2a_metal/mtl_cachefile.c)
    target_include_directories(test_mtl_cachefile PRIVATE ${XBOXRECOMP_DIR}/src)
    add_test(NAME mtl_cachefile COMMAND test_mtl_cachefile)
    add_executable(test_mtl_util tests/test_mtl_util.c ${XBOXRECOMP_DIR}/src/nv2a_metal/mtl_util.c)
    target_include_directories(test_mtl_util PRIVATE ${XBOXRECOMP_DIR}/src)
    add_test(NAME mtl_util COMMAND test_mtl_util)
    # The pushbuffer executor's pure parts: vertex-program opcodes, the culling slice and bound, attribute
    # formats, SET_VERTEX_DATA*, near-plane clipping.
    add_executable(test_nv2a_exec tests/test_nv2a_exec.c ${XBOXRECOMP_DIR}/src/kernel/nv2a_vsh.c
                                  ${XBOXRECOMP_DIR}/src/kernel/nv2a_vtx.c)
    target_include_directories(test_nv2a_exec PRIVATE ${XBOXRECOMP_DIR}/src)
    target_link_libraries(test_nv2a_exec PRIVATE m)
    add_test(NAME nv2a_exec COMMAND test_nv2a_exec)
    # The APU voice fetch: a looping voice plays its last sample (EBO) on every lap.
    add_executable(test_apu_loop_end tests/test_apu_loop_end.c)
    target_include_directories(test_apu_loop_end PRIVATE ${XBOXRECOMP_DIR}/src/apu ${XBOXRECOMP_DIR}/src)
    target_link_libraries(test_apu_loop_end PRIVATE xbox_apu m)
    add_test(NAME apu_loop_end COMMAND test_apu_loop_end)
    # The APU mix's limiter and interpolator (apu_mixmath.h).
    add_executable(test_apu_mixmath tests/test_apu_mixmath.c)
    target_include_directories(test_apu_mixmath PRIVATE ${XBOXRECOMP_DIR}/src/apu)
    target_link_libraries(test_apu_mixmath PRIVATE m)
    add_test(NAME apu_mixmath COMMAND test_apu_mixmath)
endif()
