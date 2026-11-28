# Copyright (c) 2025 STMicroelectronics
#
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(${ZEPHYR_BASE}/drivers)
zephyr_sources(
  soc.c
  )

zephyr_include_directories(.)

if(CONFIG_BUILD_OUTPUT_BIN)
  # Image with the STM32 header, as run by the Boot ROM and boot loaders
  math(EXPR load_address "${CONFIG_FLASH_BASE_ADDRESS} + ${CONFIG_FLASH_LOAD_OFFSET}"
       OUTPUT_FORMAT HEXADECIMAL
  )
  set(stm32_image ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.stm32)
  set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
    COMMAND ${PYTHON_EXECUTABLE} ${ZEPHYR_BASE}/soc/st/stm32/common/gen_stm32mp1_image.py
            --elf ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.elf
            --bin ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin
            --load-address ${load_address}
            --header-version 2.0
            -o ${stm32_image}
  )
  set_property(GLOBAL APPEND PROPERTY extra_post_build_byproducts ${stm32_image})
endif()

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_a_r/scripts/linker.ld CACHE INTERNAL "")
