# Builds the firmware (src/main.cpp) and the unit tests as PC programs, using the
# shims in test/host/shim. Works with MSVC (Visual Studio), MinGW-w64, GCC and Clang.
#
#   cmake -B build
#   cmake --build build --config Release
#   build\Release\clubhouse_host.exe        (then open http://127.0.0.1:8080/)
#   ctest --test-dir build -C Release       (runs ws_test)
#
# Or open the folder in Visual Studio ("Open a local folder"); it picks this file up.
# Requires Python 3 and Node.js/npm on PATH: gen_content.py runs before each build
# (it skips steps that are already up to date).
# Environment variables at run time: PORT (default 8080), BIND (default 127.0.0.1),
# PORTAL=1 (pretend the Wi-Fi connection failed, to run the setup portal).
cmake_minimum_required(VERSION 3.16)
project(clubhouse_host C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(GEN_C
    ${ROOT}/src/interface_buffers.c
    ${ROOT}/src/buffers.c)
set(GEN_H
    ${ROOT}/include/interface_buffers.h
    ${ROOT}/include/buffers.h
    ${ROOT}/include/httpd_content.h
    ${ROOT}/include/portal_content.h)

# ---- code generation (htcw_buffers, Vite build, clasptree) ----------------
# Run once at configure time so the generated files exist for the IDE...
if(NOT EXISTS ${ROOT}/include/httpd_content.h OR NOT EXISTS ${ROOT}/include/portal_content.h
   OR NOT EXISTS ${ROOT}/src/buffers.c)
    message(STATUS "Running gen_content.py")
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${ROOT}/gen_content.py
        WORKING_DIRECTORY ${ROOT}
        RESULT_VARIABLE GEN_RESULT)
    if(NOT GEN_RESULT EQUAL 0)
        message(FATAL_ERROR "gen_content.py failed (is Node.js/npm on PATH?)")
    endif()
endif()
# ...and before every build, so edits to www/ or interface.h are picked up.
add_custom_target(gen_content
    COMMAND ${Python3_EXECUTABLE} ${ROOT}/gen_content.py
    WORKING_DIRECTORY ${ROOT}
    BYPRODUCTS ${GEN_C} ${GEN_H}
    COMMENT "gen_content.py: buffers, vite, clasptree (site and portal)"
    VERBATIM)
set_source_files_properties(${GEN_C} ${GEN_H} PROPERTIES GENERATED TRUE)

function(clubhouse_host_settings target)
    target_include_directories(${target} PRIVATE
        ${ROOT}/test/host/shim   # Arduino.h, ESP8266WiFi.h, ... stand-ins
        ${ROOT}/test/host        # sha1.h
        ${ROOT}/include)
    add_dependencies(${target} gen_content)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3 /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
    if(WIN32)
        target_link_libraries(${target} PRIVATE ws2_32)
        if(MINGW)
            # so the .exe runs without MinGW's runtime DLLs on PATH
            target_link_options(${target} PRIVATE -static)
        endif()
    endif()
endfunction()

# ---- the firmware, running on the PC ---------------------------------------
# test/host/sha1.c stands in for the ESP8266 core's BearSSL SHA-1
# (src/sha1.c, if present, is not used).
add_executable(clubhouse_host
    ${ROOT}/src/main.cpp
    ${ROOT}/src/ui.cpp
    ${ROOT}/src/net.cpp
    ${ROOT}/src/portal.cpp
    ${ROOT}/src/httpd_send.cpp
    ${ROOT}/src/ws_proto.c
    ${ROOT}/src/dns_reply.c
    ${GEN_C}
    ${ROOT}/test/host/sha1.c
    ${ROOT}/test/host/shim/host_main.cpp)
clubhouse_host_settings(clubhouse_host)
if(MSVC)
    # F5 in Visual Studio runs this one
    set_property(DIRECTORY ${ROOT} PROPERTY VS_STARTUP_PROJECT clubhouse_host)
endif()

# ---- unit tests -------------------------------------------------------------
add_executable(ws_test
    ${ROOT}/test/host/ws_test.c
    ${ROOT}/src/ws_proto.c
    ${GEN_C}
    ${ROOT}/test/host/sha1.c)
clubhouse_host_settings(ws_test)

enable_testing()
add_test(NAME ws_test COMMAND ws_test)
