#
# Copyright (c) 2020 Nordic Semiconductor ASA
#
# SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
#

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(coap_client_server)

# DEVICE_ID is now configured via Kconfig (prj.conf)
# The value from CONFIG_DEVICE_ID will be available as a compile definition

# ========== POSIX STUBS (CRITICAL - Must be linked first) ==========
# These stubs provide missing POSIX functions that Lua expects
# Must be added before Lua sources to resolve symbols properly
set(app_sources 
    posix_stubs.c
    src/imu_handler.c
    src/lua_bindings.c
    src/main.c
    src/coap_client_logic.c
    src/coap_server_logic.c
    src/observer.c
    src/shell_commands.c
    src/distance_sensor.c
    src/filesystem.c
    src/udp_lua_receiver.c
    src/lua_script.c
    # SH2 Sensor Hub Library
    lib/sh2.c
    lib/shtp.c
    lib/sh2_SensorValue.c
    lib/sh2_util.c
    lib/euler.c
)

# ========== LUA CONFIGURATION ==========
# Copy custom luaconf.h to build directory
# This configures Lua for embedded systems (no POSIX, no longjmp, etc.)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/luaconf_custom.h
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build/luaconf.h
    COPYONLY
)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/luaconf_custom.h
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build/luaconf_custom.h
    COPYONLY
)

# ========== LUA CORE LIBRARY ==========
# Lua 5.4.7 core interpreter files
# Only includes essential files - no I/O library, no OS library
set(LUA_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lapi.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lauxlib.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lcode.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lctype.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ldebug.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ldo.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ldump.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lfunc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lgc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/llex.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lmem.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lobject.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lopcodes.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lparser.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lstate.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lstring.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ltable.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ltm.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lundump.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lvm.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lzio.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lbaselib.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/ltablib.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lstrlib.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lmathlib.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lutf8lib.c
)

# Create static library for Lua
add_library(lua_embedded STATIC ${LUA_CORE_SOURCES})

# Lua include paths (use custom luaconf.h from build directory)
target_include_directories(lua_embedded BEFORE PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7
)

# ARM Cortex-M33 compilation flags (nRF5340)
# CRITICAL: Match Zephyr's FPU configuration
target_compile_options(lua_embedded PRIVATE
    -mcpu=cortex-m33
    -mthumb
    -mfpu=fpv5-sp-d16
    -mfloat-abi=hard
    -mfp16-format=ieee
)

# Lua compile-time definitions
# These disable POSIX features that don't exist in Zephyr
target_compile_definitions(lua_embedded PRIVATE
    LUA_USE_POSIX=0      # Don't use POSIX features
    LUA_USE_C89=1        # Use C89 compatibility mode
    LUA_USE_LONGJMP=0    # Don't use setjmp/longjmp (we stub them)
    LUA_USE_APICHECK=0   # Disable API checks (saves memory)
)

# ========== MAIN APPLICATION ==========
target_sources(app PRIVATE ${app_sources})

# Application include paths
target_include_directories(app PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7
    ${CMAKE_CURRENT_SOURCE_DIR}/lib
)

# Link Lua library with application
target_link_libraries(app PRIVATE lua_embedded)
