cmake_minimum_required(VERSION 3.20.0)

add_definitions("-Wfatal-errors")
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(ot-imu)

# Add posix_stubs.c first to ensure symbols are available
set(app_sources 
    src/posix_stubs.c
    src/main.c
    src/lua_bindings.c
    src/openthread_handler.c
    src/filesystem_handler.c
    src/imu_handler.c
    src/sensor_parser.c
    src/peer_data_store.c
    src/udp_lua_receiver.c
    src/udp_test.c
    src/shell_commands.c
    lib/sh2/sh2.c
    lib/sh2/sh2_util.c
    lib/sh2/sh2_SensorValue.c
    lib/sh2/shtp.c
)

# Lua library setup
set(LUA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7)

# Copy luaconf_custom.h to build directory as both luaconf.h and luaconf_custom.h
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

# Add minimal Lua core files (same as coap_client)
set(LUA_CORE_SOURCES
    ${LUA_DIR}/lapi.c
    ${LUA_DIR}/lauxlib.c
    ${LUA_DIR}/lcode.c
    ${LUA_DIR}/lctype.c
    ${LUA_DIR}/ldebug.c
    ${LUA_DIR}/ldo.c
    ${LUA_DIR}/ldump.c
    ${LUA_DIR}/lfunc.c
    ${LUA_DIR}/lgc.c
    ${LUA_DIR}/llex.c
    ${LUA_DIR}/lmem.c
    ${LUA_DIR}/lobject.c
    ${LUA_DIR}/lopcodes.c
    ${LUA_DIR}/lparser.c
    ${LUA_DIR}/lstate.c
    ${LUA_DIR}/lstring.c
    ${LUA_DIR}/ltable.c
    ${LUA_DIR}/ltm.c
    ${LUA_DIR}/lundump.c
    ${LUA_DIR}/lvm.c
    ${LUA_DIR}/lzio.c
    ${LUA_DIR}/lbaselib.c
    ${LUA_DIR}/ltablib.c
    ${LUA_DIR}/lstrlib.c
    ${LUA_DIR}/lmathlib.c
    ${LUA_DIR}/lutf8lib.c
)

# Create a library for Lua with controlled compilation
add_library(lua_embedded STATIC ${LUA_CORE_SOURCES})

# CRITICAL: Set include directories with our custom luaconf.h FIRST
target_include_directories(lua_embedded BEFORE PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build  # Our custom luaconf.h location
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7   # Other Lua headers
)

# CRITICAL: Ensure Lua library uses same CPU architecture as main build
target_compile_options(lua_embedded PRIVATE
    -mcpu=cortex-m33
    -mthumb
    -mfpu=fpv5-sp-d16
    -mfloat-abi=hard
    -mfp16-format=ieee
)

# CRITICAL: Completely disable setjmp/longjmp at compile time
target_compile_definitions(lua_embedded PRIVATE
    LUA_USE_POSIX=0
    LUA_USE_C89=1
    LUA_USE_LONGJMP=0
    LUA_USE_APICHECK=0
)

# Include all header files
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/lib)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/lib/sh2)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/interface)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/littlefs)
include_directories(${LUA_DIR})
include_directories(AFTER include)

# Main application
target_sources(app PRIVATE ${app_sources})

# Include directories for the app
target_include_directories(app PRIVATE
    interface
    ${CMAKE_CURRENT_BINARY_DIR}/lua_build  # Our custom luaconf.h
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7  # Lua headers
)

# Link everything together
target_link_libraries(app PRIVATE lua_embedded)
