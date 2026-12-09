# Copyright (c) 2025 STMicroelectronics
#
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(${ZEPHYR_BASE}/drivers)
zephyr_sources(
  soc.c
  )

zephyr_include_directories(.)

if(CONFIG_BUILD_WITH_TFA)
  math(EXPR load_address "${CONFIG_FLASH_BASE_ADDRESS} + ${CONFIG_FLASH_LOAD_OFFSET}"
       OUTPUT_FORMAT HEXADECIMAL
  )
  set(fip ${PROJECT_BINARY_DIR}/fip.bin)

  if(CONFIG_TFA_MAKE_BUILD_TYPE_DEBUG)
    set(tfa_build_type debug)
  else()
    set(tfa_build_type release)
  endif()
  set(tfa_out ${CMAKE_BINARY_DIR}/tfa/${TFA_PLAT}/${tfa_build_type})
  set(fiptool ${tfa_out}/tools/fiptool/fiptool)
endif()

if(CONFIG_BUILD_WITH_TFA AND CONFIG_ARMV7_A_NS)
  # TF-A BL2 loads OP-TEE as BL32 and Zephyr as BL33, which OP-TEE starts in
  # non-secure state. OP-TEE comes prebuilt from OPTEE_BIN_DIR or is built
  # with CONFIG_BUILD_WITH_OPTEE. The FW_CONFIG is the one TF-A builds from
  # fdts/<name>-fw-config.dts for DTB_FILE_NAME=<name>.dtb. It places BL33 at
  # the start of the DDR and lists a HW_CONFIG, which is the Zephyr devicetree.
  # tee-pageable_v2.bin is empty or missing when OP-TEE has no pager.
  if(NOT load_address EQUAL 0xc0000000)
    message(FATAL_ERROR "TF-A loads BL33 at 0xc0000000, but the Zephyr image starts at "
                        "${load_address}")
  endif()
  zephyr_get(OPTEE_BIN_DIR)
  if(OPTEE_BIN_DIR)
    set(optee_out ${OPTEE_BIN_DIR})
    foreach(image tee-header_v2.bin tee-pager_v2.bin)
      if(NOT EXISTS ${optee_out}/${image})
        message(FATAL_ERROR "OPTEE_BIN_DIR has no ${image}: ${optee_out}")
      endif()
    endforeach()
  elseif(CONFIG_BUILD_WITH_OPTEE)
    set(optee_out ${CMAKE_BINARY_DIR}/optee/core)
  else()
    message(FATAL_ERROR "Zephyr runs as BL33 after OP-TEE: enable CONFIG_BUILD_WITH_OPTEE "
                        "or set OPTEE_BIN_DIR to a directory with prebuilt OP-TEE images")
  endif()
  set(optee_images
      ${optee_out}/tee-header_v2.bin
      ${optee_out}/tee-pager_v2.bin
  )
  set(optee_args
      --tos-fw ${optee_out}/tee-header_v2.bin
      --tos-fw-extra1 ${optee_out}/tee-pager_v2.bin
  )
  if(NOT OPTEE_BIN_DIR OR EXISTS ${optee_out}/tee-pageable_v2.bin)
    list(APPEND optee_images ${optee_out}/tee-pageable_v2.bin)
    list(APPEND optee_args --tos-fw-extra2 ${optee_out}/tee-pageable_v2.bin)
  endif()
  string(REGEX MATCH "DTB_FILE_NAME=([^;]+)\\.dtb" tfa_dtb_file "${TFA_EXTRA_ARGS}")
  set(fw_config ${tfa_out}/fdts/${CMAKE_MATCH_1}-fw-config.dtb)
  set(hw_config ${PROJECT_BINARY_DIR}/tfa_hw_config.dtb)

  add_custom_command(
    OUTPUT ${fip}
    COMMAND ${DTC} -q -I dts -O dtb -o ${hw_config} ${PROJECT_BINARY_DIR}/zephyr.dts
    COMMAND ${fiptool} create --fw-config ${fw_config} --hw-config ${hw_config}
            ${optee_args}
            --nt-fw ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin ${fip}
    DEPENDS ${PROJECT_BINARY_DIR}/zephyr.dts
            ${optee_images}
            ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin
    BYPRODUCTS ${hw_config}
  )
  add_custom_target(tfa_fip ALL DEPENDS ${fip})
  add_dependencies(tfa_fip tfa)
  if(NOT OPTEE_BIN_DIR)
    add_dependencies(tfa_fip optee)
  endif()
elseif(CONFIG_BUILD_WITH_TFA)
  # TF-A BL2 loads Zephyr from the FIP and runs it as BL32 in secure state.
  dt_chosen(flash_path PROPERTY "zephyr,flash")
  dt_chosen(sram_path PROPERTY "zephyr,sram")
  dt_reg_addr(flash_base PATH ${flash_path})
  dt_reg_size(flash_size PATH ${flash_path})
  dt_reg_addr(sram_base PATH ${sram_path})
  dt_reg_size(sram_size PATH ${sram_path})
  math(EXPR bl32_max_size "${CONFIG_FLASH_SIZE} * 1024" OUTPUT_FORMAT HEXADECIMAL)

  set(fw_config_in ${PROJECT_BINARY_DIR}/tfa_fw_config.dts.in)
  set(fw_config_dts ${PROJECT_BINARY_DIR}/tfa_fw_config.dts)
  set(fw_config ${PROJECT_BINARY_DIR}/tfa_fw_config.dtb)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/tfa_fw_config.dts.in ${fw_config_in} @ONLY)

  # The template takes the TZC-400 attribute macros from the TF-A headers.
  zephyr_dt_preprocess(
    CPP ${CMAKE_C_COMPILER}
    SOURCE_FILES ${fw_config_in}
    OUT_FILE ${fw_config_dts}
    INCLUDE_DIRECTORIES ${ZEPHYR_TRUSTED_FIRMWARE_A_MODULE_DIR}/include
  )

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
