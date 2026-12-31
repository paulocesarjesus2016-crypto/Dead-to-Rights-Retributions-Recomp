# DeadToRightsRecomp - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(DeadToRightsRecomp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.15.0 REQUIRED CONFIG)
endif ()
rexglue_project(DeadToRightsRecomp OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(DEADTORIGHTSRECOMP_HOST_SOURCES
    src/DeadToRightsRecomp_hooks.cpp
    src/GameWindowTweaks.cpp
    src/GraphicsOverlay.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(DeadToRightsRecomp_common OBJECT ${DEADTORIGHTSRECOMP_HOST_SOURCES})
rexglue_setup_host_library(DeadToRightsRecomp_common)

if (WIN32)
  add_executable(DeadToRightsRecomp WIN32 src/main.cpp)
else ()
  add_executable(DeadToRightsRecomp src/main.cpp)
endif ()

rexglue_setup_target(DeadToRightsRecomp)
target_link_libraries(DeadToRightsRecomp PRIVATE DeadToRightsRecomp_common)

# Sem exigencia de AVX/AVX2/AVX-512: o executavel, a biblioteca host e o codigo recompilado
# ficam restritos ao piso SSE4.1 (as DLLs do SDK ReXGlue so usam AVX apos checar a CPU via CPUID).
if (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
  foreach (_dtr_no_avx_target IN ITEMS DeadToRightsRecomp DeadToRightsRecomp_common
                                       DeadToRightsRecomp_recompiled)
    if (TARGET ${_dtr_no_avx_target})
      target_compile_options(${_dtr_no_avx_target} PRIVATE -mno-avx -mno-avx2 -mno-avx512f)
    endif ()
  endforeach ()
endif ()
