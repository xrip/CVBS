cmake_minimum_required(VERSION 3.20)
project(cvbs_ntsc C ASM)

option(NTSC_USE_ASM "Enable architecture-specific assembly kernels" OFF)
option(NTSC_STANDARD_PAL "Build PAL-50 timing instead of NTSC 240p" OFF)
option(NTSC_DOUBLE_BUFFER "Use ping-pong 2-line duty buffer" ON)
option(NTSC_HAL_USE_DMA "Use TIM1_UP DMA instead of CPU-fed PWM loop" ON)
option(NTSC_LUT_IN_SRAM "Place 64-byte nibble LUT in SRAM" ON)
set(NTSC_WIDTH "256" CACHE STRING "Active horizontal pixels (multiple of 8)")

set(CORE_SOURCES
    core/ntsc_video.c
    core/ntsc_font8x8.c
    core/ntsc_console.c
)

function(configure_ntsc_target target)
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/core)
    target_compile_options(${target} PRIVATE -O2 -ffunction-sections -fdata-sections)
    target_link_libraries(${target} PRIVATE gcc)
    target_compile_definitions(${target} PRIVATE
        NTSC_WIDTH=${NTSC_WIDTH}u
        NTSC_USE_ASM=$<BOOL:${NTSC_USE_ASM}>
        NTSC_STANDARD_PAL=$<BOOL:${NTSC_STANDARD_PAL}>
        NTSC_DOUBLE_BUFFER=$<BOOL:${NTSC_DOUBLE_BUFFER}>
        NTSC_HAL_USE_DMA=$<BOOL:${NTSC_HAL_USE_DMA}>
        NTSC_LUT_IN_SRAM=$<BOOL:${NTSC_LUT_IN_SRAM}>
    )
endfunction()

function(add_sim_targets sim_name bench_name ld_script)
    set(plat_sources ${ARGN})
    foreach(pair "${sim_name};1" "${bench_name};0")
        list(GET pair 0 tgt)
        list(GET pair 1 dump_frames)
        add_executable(${tgt}
            ${CORE_SOURCES}
            ${ARCH_ASM_SOURCES}
            sim/sim_common.c
            ${plat_sources}
        )
        configure_ntsc_target(${tgt})
        target_include_directories(${tgt} PRIVATE ${CMAKE_SOURCE_DIR}/sim)
        target_compile_definitions(${tgt} PRIVATE SIM_DUMP_FRAMES=${dump_frames})
        if(ARCH_ASM_SOURCES)
            target_compile_definitions(${tgt} PRIVATE SIM_HAS_ASM=1)
        endif()
        target_link_options(${tgt} PRIVATE -T${CMAKE_SOURCE_DIR}/${ld_script})
    endforeach()
endfunction()

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
    set(ARCH_ASM_SOURCES arch/cortex_m0/ntsc_kernels_m0.S)
    add_sim_targets(sim_m0.elf sim_bench_m0.elf
        sim/arm_microbit/microbit.ld
        sim/arm_microbit/startup_m0.S
        sim/arm_microbit/platform_microbit.c
    )
    add_executable(fw_py32f003.elf
        ${CORE_SOURCES}
        ${ARCH_ASM_SOURCES}
        hal/py32f003/ntsc_hal_py32f003.c
        hal/py32f003/example_py32f003.c
    )
    configure_ntsc_target(fw_py32f003.elf)
    target_include_directories(fw_py32f003.elf PRIVATE ${CMAKE_SOURCE_DIR}/hal/py32f003)
    target_link_options(fw_py32f003.elf PRIVATE -T${CMAKE_SOURCE_DIR}/hal/py32f003/py32f003.ld)
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "riscv32")
    set(ARCH_ASM_SOURCES arch/rv32ec/ntsc_kernels_rv32ec.S)
    add_sim_targets(sim_rv32ec.elf sim_bench_rv32ec.elf
        sim/riscv_sifive_e/sifive_e.ld
        sim/riscv_sifive_e/startup_rv32ec.S
        sim/riscv_sifive_e/platform_sifive_e.c
    )
    add_executable(fw_ch32v003.elf
        ${CORE_SOURCES}
        ${ARCH_ASM_SOURCES}
        hal/ch32v003/ntsc_hal_ch32v003.c
        hal/ch32v003/example_ch32v003.c
    )
    configure_ntsc_target(fw_ch32v003.elf)
    target_include_directories(fw_ch32v003.elf PRIVATE ${CMAKE_SOURCE_DIR}/hal/ch32v003)
    target_link_options(fw_ch32v003.elf PRIVATE -T${CMAKE_SOURCE_DIR}/hal/ch32v003/ch32v003.ld)
endif()
