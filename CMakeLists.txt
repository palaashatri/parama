cmake_minimum_required(VERSION 3.28)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
project(PARAMA VERSION 0.1.0 LANGUAGES C ASM)
if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "PARAMA M0-M1 requires Clang/LLD")
endif()
# Everything that differs between CPUs is in this block and kernel/arch/<cpu>/.
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
  set(ARCH_DIR kernel/arch/x86_64)
  set(ARCH_SOURCES ${ARCH_DIR}/entry.S ${ARCH_DIR}/arch.c ${ARCH_DIR}/paging.c
    ${ARCH_DIR}/traps.c ${ARCH_DIR}/vectors.S)
  set(ARCH_OPTIONS -mcmodel=kernel -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mno-80387)
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
  set(ARCH_DIR kernel/arch/arm64)
  set(ARCH_SOURCES ${ARCH_DIR}/entry.S ${ARCH_DIR}/arch.c ${ARCH_DIR}/paging.c
    ${ARCH_DIR}/pl011.c kernel/core/devicetree/devicetree.c)
  # Strict alignment: device memory and early boot must not see unaligned access.
  set(ARCH_OPTIONS -mgeneral-regs-only -mstrict-align)
else()
  message(FATAL_ERROR "Use a PARAMA toolchain file: x86_64-none or arm64-none")
endif()
option(PARAMA_FAULT_TEST "Read a bad address after boot, to test fault reporting" OFF)
set(KERNEL_SOURCES
  kernel/main.c
  ${ARCH_SOURCES}
  kernel/core/console/serial.c
  kernel/core/memory/boot_alloc.c
  kernel/core/memory/frames.c
  kernel/core/memory/vm.c
  kernel/core/display/boot_display.c
)
add_executable(kernel.elf ${KERNEL_SOURCES})
target_include_directories(kernel.elf PRIVATE kernel/include third_party)
target_compile_options(kernel.elf PRIVATE
  $<$<COMPILE_LANGUAGE:C>:-std=c2x> -O2 -g ${ARCH_OPTIONS} -ffreestanding
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=.
  -ffile-prefix-map=${CMAKE_BINARY_DIR}=.
  -fdebug-compilation-dir=. -fno-stack-protector -fno-pic -fno-pie
  -Wall -Wextra -Werror -Wconversion -Wshadow -Wstrict-prototypes
)
target_link_options(kernel.elf PRIVATE
  -fuse-ld=lld -nostdlib -static
  -Wl,-T,${CMAKE_SOURCE_DIR}/${ARCH_DIR}/linker.ld
  -Wl,-z,max-page-size=0x1000 -Wl,--build-id=none
)
set_target_properties(kernel.elf PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  LINK_DEPENDS "${CMAKE_SOURCE_DIR}/${ARCH_DIR}/linker.ld"
)
if(PARAMA_FAULT_TEST)
  target_compile_definitions(kernel.elf PRIVATE PARAMA_FAULT_TEST=1)
  target_sources(kernel.elf PRIVATE kernel/core/fault_test.c)
endif()
