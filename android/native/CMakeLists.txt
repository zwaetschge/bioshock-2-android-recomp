# libbioshock2recomp.so: clean-room Win32 runtime + Lazy JIT (or optional AOT bundle)
# + D3D11/DXGI bridge over DXVK Native 1.9.2b for arm64-v8a (16-KiB page aligned, ARMv8.0-A baseline).
cmake_minimum_required(VERSION 3.22)
project(bioshock2recomp C CXX ASM)
set(AC_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PCRECOMP ${AC_ROOT}/third_party/pcrecomp)
option(AC_LAZY_JIT "Build clean-room Lazy JIT arm64 library (zero generated C)" ON)
set(AC_JIT_LIB "" CACHE FILEPATH "path to arm64 libacjit.a when AC_LAZY_JIT=ON")
set(AC_AOT_BUNDLE "" CACHE FILEPATH "optional precompiled ARM64 AOT bundle (.bin) linked into libbioshock2recomp.so")
set(DXVK_SOURCE ${AC_ROOT}/work/dxvk-source CACHE PATH "prepared DXVK (d3d11+dxgi)")
file(GLOB RT_SOURCES CONFIGURE_DEPENDS ${AC_ROOT}/runtime/src/*.c)

set(COMMON_DEFS RECOMP_STRICT_ICALL RECOMP_X87_WINDOW "RECOMP_TLS=__thread" RECOMP_CPU_STRUCT RECOMP_CPU_TLS_SLOT=2 RECOMP_FAST_DISPATCH AC_LAZY_JIT)

# Strip NDK's default Cortex-A53 erratum 843419 linker workaround.
foreach(v CMAKE_SHARED_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS_RELEASE CMAKE_EXE_LINKER_FLAGS)
  if(DEFINED ${v})
    string(REPLACE "-Wl,--fix-cortex-a53-843419" "" ${v} "${${v}}")
    string(REPLACE "--fix-cortex-a53-843419" "" ${v} "${${v}}")
  endif()
endforeach()

add_link_options("-Wl,-z,max-page-size=16384")

add_subdirectory(${AC_ROOT}/gfx/dxvk dxvk)
target_compile_options(tm_dxvk PRIVATE -march=armv8-a -moutline-atomics)

add_library(bs2_d3d11 STATIC ${AC_ROOT}/gfx/d3d11/d3d11_bridge.cpp)
target_include_directories(bs2_d3d11 PRIVATE ${AC_ROOT}/runtime/include ${PCRECOMP}/runtime/recomp32 ${AC_ROOT}/gfx/d3d11)
target_link_libraries(bs2_d3d11 PRIVATE tm_dxvk)
target_compile_definitions(bs2_d3d11 PRIVATE ${COMMON_DEFS})
target_compile_options(bs2_d3d11 PRIVATE -O3 -march=armv8-a -moutline-atomics -fno-stack-protector -g -w -fno-strict-aliasing -fsigned-char)
set_property(TARGET bs2_d3d11 PROPERTY POSITION_INDEPENDENT_CODE ON)

set(ADRENO_DIR "")
if(EXISTS ${AC_ROOT}/third_party/libadrenotools/CMakeLists.txt)
  set(ADRENO_DIR ${AC_ROOT}/third_party/libadrenotools)
  add_subdirectory(${ADRENO_DIR} adrenotools)
endif()

set(AOT_SOURCES "")
if(AC_AOT_BUNDLE AND EXISTS "${AC_AOT_BUNDLE}")
  set(AOT_ASM "${CMAKE_CURRENT_BINARY_DIR}/aot_bundle.S")
  file(WRITE "${AOT_ASM}"
    ".section .rodata.aot_bundle,\"a\",@progbits\n"
    ".balign 16\n"
    ".globl ac_aot_bundle_start\n"
    ".hidden ac_aot_bundle_start\n"
    "ac_aot_bundle_start:\n"
    "  .incbin \"${AC_AOT_BUNDLE}\"\n"
    ".globl ac_aot_bundle_end\n"
    ".hidden ac_aot_bundle_end\n"
    "ac_aot_bundle_end:\n")
  list(APPEND AOT_SOURCES "${AOT_ASM}")
endif()

add_library(bioshock2recomp SHARED
  ${CMAKE_CURRENT_SOURCE_DIR}/jni_main.c
  ${CMAKE_CURRENT_SOURCE_DIR}/vk_driver.cpp
  ${RT_SOURCES}
  ${AOT_SOURCES})
target_include_directories(bioshock2recomp PRIVATE ${AC_ROOT}/runtime/include ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(bioshock2recomp PRIVATE ${COMMON_DEFS})
if(AOT_SOURCES)
  target_compile_definitions(bioshock2recomp PRIVATE AC_AOT_BUNDLE=1)
endif()
if(ADRENO_DIR)
  target_compile_definitions(bioshock2recomp PRIVATE AC_ADRENOTOOLS)
  target_link_libraries(bioshock2recomp PRIVATE adrenotools)
  target_link_options(bioshock2recomp PRIVATE "-Wl,--exclude-libs,libadrenotools.a:liblinkernsbypass.a")
endif()
target_compile_options(bioshock2recomp PRIVATE -O2 -march=armv8-a -moutline-atomics -fno-stack-protector -g -Wall -Wno-unused-parameter -Wno-missing-field-initializers -fno-strict-aliasing -fsigned-char)
target_link_libraries(bioshock2recomp PRIVATE ${AC_JIT_LIB} bs2_d3d11 tm_dxvk vulkan aaudio log android m)
target_link_options(bioshock2recomp PRIVATE "-Wl,-z,max-page-size=16384")
set_target_properties(bioshock2recomp PROPERTIES LINKER_LANGUAGE CXX)
