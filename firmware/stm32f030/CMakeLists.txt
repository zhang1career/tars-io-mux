cmake_minimum_required(VERSION 3.22)

#
# tars-io-mux 从机固件（STM32F030K6）
#
# HAL / CMSIS / 启动文件 / 链接脚本来自 STM32CubeF0（见 README.md）。
#

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

# Prefer Arm GNU Toolchain (same policy as tars/cmake/gcc-arm-none-eabi.cmake)
set(TOOLCHAIN_BIN_DIR "")
file(GLOB _ARM_TOOLCHAIN_GCCS "/Applications/ArmGNUToolchain/*/arm-none-eabi/bin/arm-none-eabi-gcc")
if(_ARM_TOOLCHAIN_GCCS)
  list(SORT _ARM_TOOLCHAIN_GCCS)
  list(REVERSE _ARM_TOOLCHAIN_GCCS)
  foreach(_gcc_candidate IN LISTS _ARM_TOOLCHAIN_GCCS)
    get_filename_component(_candidate_bin_dir "${_gcc_candidate}" DIRECTORY)
    get_filename_component(_candidate_root "${_candidate_bin_dir}" DIRECTORY)
    if(EXISTS "${_candidate_root}/arm-none-eabi/include/stdint.h")
      set(TOOLCHAIN_BIN_DIR "${_candidate_bin_dir}")
      break()
    endif()
  endforeach()
endif()

if(TOOLCHAIN_BIN_DIR)
  set(CMAKE_C_COMPILER   "${TOOLCHAIN_BIN_DIR}/arm-none-eabi-gcc" CACHE FILEPATH "" FORCE)
  set(CMAKE_ASM_COMPILER "${TOOLCHAIN_BIN_DIR}/arm-none-eabi-gcc" CACHE FILEPATH "" FORCE)
  set(CMAKE_OBJCOPY      "${TOOLCHAIN_BIN_DIR}/arm-none-eabi-objcopy" CACHE FILEPATH "" FORCE)
  set(CMAKE_SIZE         "${TOOLCHAIN_BIN_DIR}/arm-none-eabi-size" CACHE FILEPATH "" FORCE)
else()
  set(CMAKE_C_COMPILER arm-none-eabi-gcc)
  set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
  set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
  set(CMAKE_SIZE arm-none-eabi-size)
endif()

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(tars-io-mux C ASM)

set(MCU_FLAGS -mcpu=cortex-m0 -mthumb)
set(BOARD_ID "0" CACHE STRING "板载 ID（首选 I2C 地址 = 0x10 + BOARD_ID）")
option(IOMUX_HW_V01A "Build for PCB v0_1a (ADG1408 bipolar 8:1 mux)" OFF)

add_compile_options(${MCU_FLAGS}
  -Wall -Wextra -ffunction-sections -fdata-sections
  $<$<CONFIG:Debug>:-Og> $<$<CONFIG:Debug>:-g3>
  $<$<CONFIG:Release>:-Os>)

add_compile_definitions(
  STM32F030x6
  USE_HAL_DRIVER
  IOMUX_BOARD_ID=${BOARD_ID})

if(IOMUX_HW_V01A)
  add_compile_definitions(IOMUX_HW_V01A=1)
endif()

set(TNB_SHARED_DIR ${CMAKE_SOURCE_DIR}/../../shared/tnb)

file(GLOB_RECURSE APP_SRC  ${CMAKE_SOURCE_DIR}/App/*.c)
file(GLOB_RECURSE CORE_SRC ${CMAKE_SOURCE_DIR}/Core/Src/*.c)

set(HAL_SRC
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_cortex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_rcc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_rcc_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_flash.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_flash_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_gpio.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_dma.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_pwr.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_pwr_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_exti.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_i2c.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_i2c_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_adc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_adc_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_tim.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Src/stm32f0xx_hal_tim_ex.c
)

add_executable(${PROJECT_NAME}.elf
  ${APP_SRC}
  ${CORE_SRC}
  ${HAL_SRC}
  ${TNB_SHARED_DIR}/tnb_crc.c
  ${CMAKE_SOURCE_DIR}/startup_stm32f030x6.s)

target_include_directories(${PROJECT_NAME}.elf PRIVATE
  ${CMAKE_SOURCE_DIR}/App
  ${CMAKE_SOURCE_DIR}/Core/Inc
  ${TNB_SHARED_DIR}
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Inc
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F0xx_HAL_Driver/Inc/Legacy
  ${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32F0xx/Include
  ${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Include)

target_link_options(${PROJECT_NAME}.elf PRIVATE
  ${MCU_FLAGS}
  -T${CMAKE_SOURCE_DIR}/STM32F030X6.ld
  --specs=nano.specs
  --specs=nosys.specs
  -Wl,--gc-sections
  -Wl,--print-memory-usage
  -Wl,-Map=${PROJECT_NAME}.map)

add_custom_command(TARGET ${PROJECT_NAME}.elf POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}.elf> ${PROJECT_NAME}.bin
  COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}.elf> ${PROJECT_NAME}.hex
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}.elf>)
