#  GDS3D, a program for viewing GDSII files in 3D.
#  Created by Jasper Velner and Michiel Soer, IC-Design Group, University of Twente: http://icd.el.utwente.nl
#
#  Copyright (C) 2026 Bertrand Pigeard
#  Copyright (C) 2012 IC-Design Group, University of Twente.
#
#  This program is free software; you can redistribute it and/or
#  modify it under the terms of the GNU Lesser General Public
#  License as published by the Free Software Foundation; either
#  version 2.1 of the License, or (at your option) any later version.
#
#  HarmonyOS (OpenHarmony) native build.
#
#  The result is an NAPI module 'libgds3d.so' that is loaded by an
#  ArkUI XComponent (see harmonyos/README.md for the integration).
#
#  Integration in a HarmonyOS application project:
#    Add to the application's src/main/cpp/CMakeLists.txt:
#        add_subdirectory(<path to GDS3D>/harmonyos gds3d)
#    and add 'gds3d' to the target_link_libraries of the application module.
#
#  Standalone build with the OHOS Native SDK (command line):
#    cmake -DCMAKE_TOOLCHAIN_FILE=$OHOS_NDK/build/cmake/ohos.toolchain.cmake \
#          -DOHOS_ARCH=arm64-v8a -DOHOS_PLATFORM=OHOS -DOHOS_STL=c++_shared \
#          -B build -S .
#    cmake --build build
#

cmake_minimum_required(VERSION 3.16)
project(GDS3D_Lib)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The OHOS toolchain compiles the debug build with -O0, but the heavy
# export stages (clipper simplification, Voronoi tessellation, mesh
# size propagation) run 10-50x slower without optimization: keep the
# engine optimized also in the debug build, otherwise the F key GEO
# export takes hours instead of minutes even on a small design. The
# debug info (-g) stays on, the hilog based diagnostics are unaffected.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	string(REPLACE "-O0" "-O2" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
	if(NOT CMAKE_C_FLAGS_DEBUG MATCHES "-O")
		set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -O2")
	endif()
	string(REPLACE "-O0" "-O2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
	if(NOT CMAKE_CXX_FLAGS_DEBUG MATCHES "-O")
		set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -O2")
	endif()
	message(STATUS "Debug build with optimization: C='${CMAKE_C_FLAGS_DEBUG}' CXX='${CMAKE_CXX_FLAGS_DEBUG}'")
endif()

if(NOT DEFINED GDS3D_SOURCE_DIR)
    set(GDS3D_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
endif()

set(MODULE_NAME gds3d)

# The desktop renderer uses the GL 1.x fixed function pipeline
# (glBegin/glEnd, matrix stacks, lights, fog). HarmonyOS only provides
# OpenGL ES 3, so harmonyos/gl1compat.cpp implements a fixed function
# compatibility layer (shaders + VBO based, see gl1compat.h) that lets
# all shared GDS3D sources compile and render unchanged.
#
# ON (default): full build, like the linux Makefile.
# OFF: build only the HarmonyOS platform layer (Wm_OHOS + XComponent
#     adapter) without the GDS3D engine, as a development scaffold. The
#     result links with undefined engine symbols (-z undefs) and cannot
#     be loaded by an application.
option(GDS3D_BUILD_RENDERER "Also compile the GDS3D renderer and GDS engine sources (requires the OpenGL ES port)" ON)

if(NOT GDS3D_BUILD_RENDERER)
    message(STATUS "GDS3D_BUILD_RENDERER is OFF: building the HarmonyOS platform layer only "
        "(development scaffold, the module still references the GDS engine symbols).")
endif()

set(GDS3D_SOURCES
    main.cpp
    xcomponent_adapter.cpp
    gl1compat.cpp
)

if(GDS3D_BUILD_RENDERER)
    file(GLOB GDSOGLVIEWER_SOURCES ${GDS3D_SOURCE_DIR}/gdsoglviewer/*.cpp)
    file(GLOB MATH_SOURCES ${GDS3D_SOURCE_DIR}/math/*.cpp)
    file(GLOB LIBGDSTO3D_SOURCES ${GDS3D_SOURCE_DIR}/libgdsto3d/*.cpp)
    file(GLOB CLIPPER_SOURCES ${GDS3D_SOURCE_DIR}/libgdsto3d/clipper/*.cpp)
    file(GLOB VORO_SOURCES ${GDS3D_SOURCE_DIR}/libgdsto3d/voro++/src/voro++.cc)
    list(APPEND GDS3D_SOURCES
        ${GDSOGLVIEWER_SOURCES}
        ${MATH_SOURCES}
        ${LIBGDSTO3D_SOURCES}
        ${CLIPPER_SOURCES}
        ${VORO_SOURCES}
    )
endif()

add_library(${MODULE_NAME} SHARED ${GDS3D_SOURCES})

# Keep every symbol of the module local. The module is self-contained: the
# NAPI registration runs from a constructor (napi_module_register in
# xcomponent_adapter.cpp) and no dynamic symbol needs to be exported.
# The renderer defines global function pointer variables named after
# OpenGL extension entry points (glRenderbufferStorageMultisampleEXT,
# glBlitFramebufferEXT, ...). With default visibility these variables are
# preemptible: the dynamic linker binds them to the same-named FUNCTIONS
# exported by the GLES driver, and Renderer::loadGLExtensions() then
# crashes writing the pointer (SIGSEGV SEGV_ACCERR on a code page).
target_compile_options(${MODULE_NAME} PRIVATE
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    # The OHOS toolchain file passes --gcc-toolchain to every compile
    # command; clang flags it as unused during compilation on every
    # single file, drowning the build log in warnings. Suppress that
    # toolchain noise.
    -Wno-unused-command-line-argument
)

if(NOT GDS3D_BUILD_RENDERER)
    # Scaffold build: the engine symbols are provided by the GDS3D renderer
    # sources, which are not compiled in this configuration
    target_link_options(${MODULE_NAME} PRIVATE -Wl,-z,undefs)
else()
    # Enable the OpenMP pragmas of the shared engine sources (clipper
    # polygon simplification, Voronoi): the export of a layout to a
    # GMSH .geo file (F key) is dominated by them. Link the static
    # OpenMP runtime of the OHOS llvm toolchain: the device does not
    # ship a shared libomp and the HAP should not carry one.
    target_compile_options(${MODULE_NAME} PRIVATE -fopenmp)
    target_link_options(${MODULE_NAME} PRIVATE -fopenmp -static-openmp)
endif()

target_include_directories(${MODULE_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${GDS3D_SOURCE_DIR}/math
    ${GDS3D_SOURCE_DIR}/gdsoglviewer
    ${GDS3D_SOURCE_DIR}/libgdsto3d
)

find_library(hilog-lib libhilog_ndk.z.so)
find_library(ace-lib libace_ndk.z.so)
find_library(napi-lib libace_napi.z.so)
find_library(egl-lib libEGL.so)
find_library(gles-lib libGLESv3.so)
find_library(native-window-lib libnative_window.so)
find_library(z-lib libz.so)

target_link_libraries(${MODULE_NAME} PUBLIC
    ${ace-lib}
    ${napi-lib}
    ${hilog-lib}
    ${egl-lib}
    ${gles-lib}
    ${native-window-lib}
    ${z-lib}
)

if(GDS3D_BUILD_RENDERER)
    find_library(openmp-lib hnp_llvmomp.z.so)
    if(openmp-lib)
        target_link_libraries(${MODULE_NAME} PUBLIC ${openmp-lib})
    endif()
endif()
