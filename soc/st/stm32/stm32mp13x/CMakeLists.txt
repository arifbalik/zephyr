# Copyright (c) 2025 STMicroelectronics
#
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(${ZEPHYR_BASE}/drivers)
zephyr_sources(
  soc.c
  )

zephyr_include_directories(.)

math(EXPR load_address "${CONFIG_FLASH_BASE_ADDRESS} + ${CONFIG_FLASH_LOAD_OFFSET}"
     OUTPUT_FORMAT HEXADECIMAL
)

if(CONFIG_BUILD_OUTPUT_BIN)
  # Image with the STM32 header, as run by the Boot ROM and boot loaders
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

if(CONFIG_BUILD_WITH_TFA)
  # TF-A BL2 runs Zephyr as BL32, in secure state, from a FIP
  dt_chosen(flash_path PROPERTY "zephyr,flash")
  dt_chosen(sram_path PROPERTY "zephyr,sram")
  dt_reg_addr(ddr_base PATH ${flash_path})
  dt_reg_addr(sram_base PATH ${sram_path})
  dt_reg_size(sram_size PATH ${sram_path})
  math(EXPR ddr_size "${sram_base} + ${sram_size} - ${ddr_base}" OUTPUT_FORMAT HEXADECIMAL)
  math(EXPR bl32_max_size "${CONFIG_FLASH_SIZE} * 1024" OUTPUT_FORMAT HEXADECIMAL)

  set(fw_config_dts ${PROJECT_BINARY_DIR}/tfa_fw_config.dts)
  set(fw_config ${PROJECT_BINARY_DIR}/tfa_fw_config.dtb)
  set(fip ${PROJECT_BINARY_DIR}/fip.bin)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/tfa_fw_config.dts.in ${fw_config_dts} @ONLY)

  if(CONFIG_TFA_MAKE_BUILD_TYPE_DEBUG)
    set(tfa_build_type debug)
  else()
    set(tfa_build_type release)
  endif()
  set(fiptool ${CMAKE_BINARY_DIR}/tfa/${TFA_PLAT}/${tfa_build_type}/tools/fiptool/fiptool)

  add_custom_command(
    OUTPUT ${fip}
    COMMAND ${DTC} -I dts -O dtb -o ${fw_config} ${fw_config_dts}
    COMMAND ${fiptool} create --fw-config ${fw_config}
            --tos-fw ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin ${fip}
    DEPENDS ${fw_config_dts} ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin
    BYPRODUCTS ${fw_config}
  )
  add_custom_target(tfa_fip ALL DEPENDS ${fip})
  add_dependencies(tfa_fip tfa)
endif()

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_a_r/scripts/linker.ld CACHE INTERNAL "")
