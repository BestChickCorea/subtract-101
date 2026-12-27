# SPDX-License-Identifier: MPL-2.0
# Subtract 101 as a plugin: VST3 (macOS, Windows, Linux) and AU (macOS), from one source with CPLUG.
#   plugin/fetch_deps.sh && tools/make_plugin_gen.sh       (CPLUG and wasm2c; the firmware, its controls and pictures)
#   cmake -S plugin -B plugin/build/cmake -DCMAKE_BUILD_TYPE=Release && cmake --build plugin/build/cmake
# The bundles land in plugin/build/cmake/out: Subtract 101.vst3 (and Subtract 101.component on macOS).
cmake_minimum_required(VERSION 3.16)
project(subtract101 VERSION 0.1.0 LANGUAGES C)

set(S101_GEN "${CMAKE_CURRENT_SOURCE_DIR}/build/gen" CACHE PATH "tools/make_plugin_gen.sh's output")
set(S101_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/deps" CACHE PATH "plugin/fetch_deps.sh's output")
set(S101_VERSION "${PROJECT_VERSION}" CACHE STRING "the version the plugin reports (the firmware's, x.y.z)")
set(NAME "Subtract 101")
set(OUT "${CMAKE_BINARY_DIR}/out")
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

foreach(f "${S101_GEN}/s101.c" "${S101_GEN}/params.h" "${S101_GEN}/art.c" "${S101_DEPS}/cplug/src/cplug.h")
    if(NOT EXISTS "${f}")
        message(FATAL_ERROR "${f} is missing: run plugin/fetch_deps.sh and tools/make_plugin_gen.sh first")
    endif()
endforeach()

set(W "${S101_DEPS}/wabt/wasm2c")
set(SOURCES
    src/plugin.c src/core.c src/panel.c
    "${S101_GEN}/s101.c" "${S101_GEN}/art.c"
    "${W}/wasm-rt-impl.c" "${W}/wasm-rt-exceptions-impl.c" "${W}/wasm-rt-mem-impl.c"
    "${S101_DEPS}/cplug/src/cplug_vst3.c")

if(APPLE)
    enable_language(OBJC)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
    endif()
    list(APPEND SOURCES src/gui_mac.m "${S101_DEPS}/cplug/src/cplug_auv2.c")
elseif(WIN32)
    list(APPEND SOURCES src/gui_win.c)
endif()

add_library(s101 MODULE ${SOURCES})
target_include_directories(s101 PRIVATE src "${S101_GEN}" third_party "${S101_DEPS}/cplug/src" "${W}")
target_compile_definitions(s101 PRIVATE
    WASM_RT_MEMCHECK_BOUNDS_CHECK=1 WASM_RT_USE_MMAP=0     # (no signal handlers in a host's process)
    CPLUG_PLUGIN_VERSION="${S101_VERSION}")
if(MSVC)
    target_compile_options(s101 PRIVATE /FI${CMAKE_CURRENT_SOURCE_DIR}/src/config.h /W3)
else()
    target_compile_options(s101 PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/config.h -O2
        -Wno-multichar -Wno-unused-parameter -Wno-unused-function -Werror=implicit-function-declaration)
endif()
if(NOT MSVC)
    target_link_libraries(s101 PRIVATE m)
endif()

string(REGEX MATCHALL "[0-9]+" V "${S101_VERSION}")
list(GET V 0 VMAJ)
list(GET V 1 VMIN)
list(GET V 2 VPAT)
math(EXPR VINT "${VMAJ} << 16 | ${VMIN} << 8 | ${VPAT}" OUTPUT_FORMAT DECIMAL)

if(APPLE)
    # one binary, two bundles: Subtract 101.vst3 and Subtract 101.component (the AU)
    target_compile_definitions(s101 PRIVATE
        CPLUG_BUILD_AUV2=1 CPLUG_AUV2_VERSION_INT=${VINT} CPLUG_AUV2_BUNDLE_ID="io.github.bestchickcorea.subtract101.component")
    target_link_libraries(s101 PRIVATE "-framework AudioToolbox" "-framework Cocoa" "-framework CoreGraphics")
    set_target_properties(s101 PROPERTIES OUTPUT_NAME "${NAME}" PREFIX "" SUFFIX "")
    foreach(kind vst3 component)
        if(kind STREQUAL "vst3")
            set(BUNDLE_ID "io.github.bestchickcorea.subtract101.vst3")
        else()
            set(BUNDLE_ID "io.github.bestchickcorea.subtract101.component")
        endif()
        configure_file(mac/Info.plist.in "${CMAKE_BINARY_DIR}/${kind}.plist" @ONLY)
    endforeach()
    add_custom_command(TARGET s101 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${OUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OUT}/${NAME}.vst3/Contents/MacOS" "${OUT}/${NAME}.component/Contents/MacOS"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:s101>" "${OUT}/${NAME}.vst3/Contents/MacOS/${NAME}"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:s101>" "${OUT}/${NAME}.component/Contents/MacOS/${NAME}"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_BINARY_DIR}/vst3.plist" "${OUT}/${NAME}.vst3/Contents/Info.plist"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_BINARY_DIR}/component.plist" "${OUT}/${NAME}.component/Contents/Info.plist"
        COMMAND ${CMAKE_COMMAND} -E echo "BNDL????" > "${OUT}/${NAME}.vst3/Contents/PkgInfo"
        COMMAND ${CMAKE_COMMAND} -E echo "BNDL????" > "${OUT}/${NAME}.component/Contents/PkgInfo"
        VERBATIM)
elseif(WIN32)
    set_target_properties(s101 PROPERTIES OUTPUT_NAME "${NAME}" PREFIX "" SUFFIX ".vst3")
    if(NOT MSVC)
        target_link_options(s101 PRIVATE -static -static-libgcc)
    endif()
    add_custom_command(TARGET s101 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${OUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OUT}/${NAME}.vst3/Contents/x86_64-win"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:s101>" "${OUT}/${NAME}.vst3/Contents/x86_64-win/${NAME}.vst3"
        VERBATIM)
else()
    set_target_properties(s101 PROPERTIES OUTPUT_NAME "${NAME}" PREFIX "" SUFFIX ".so")
    add_custom_command(TARGET s101 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${OUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OUT}/${NAME}.vst3/Contents/x86_64-linux"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:s101>" "${OUT}/${NAME}.vst3/Contents/x86_64-linux/${NAME}.so"
        VERBATIM)
endif()
