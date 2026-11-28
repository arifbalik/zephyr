# Copyright The Zephyr Project Contributors
# SPDX-License-Identifier: Apache-2.0

# The loader is only needed for applications that run from DDR
if(SB_CONFIG_STM32MP1_LOADER AND NOT BOARD_QUALIFIERS MATCHES "/sysram$")
  set(image stm32mp1_loader)

  ExternalZephyrProject_Add(
    APPLICATION ${image}
    SOURCE_DIR ${ZEPHYR_BASE}/samples/boards/st/stm32mp1_loader
    BOARD ${BOARD}/${BOARD_QUALIFIERS}/sysram
  )

  set_config_bool(${image} CONFIG_STM32MP1_LOADER_SD "${SB_CONFIG_STM32MP1_LOADER_SD}")
  set_config_bool(${image} CONFIG_STM32MP1_LOADER_USB "${SB_CONFIG_STM32MP1_LOADER_USB}")
  if(SB_CONFIG_STM32MP1_LOADER_SD)
    set_config_string(${image} CONFIG_STM32MP1_LOADER_PARTITION
                      "${SB_CONFIG_STM32MP1_LOADER_PARTITION}")
  endif()

  # The Boot ROM gets the loader, then the loader gets the application over USB DFU
  sysbuild_cache_set(VAR ${DEFAULT_IMAGE}_BOARD_FLASH_RUNNER dfu-util)
  sysbuild_add_dependencies(FLASH ${DEFAULT_IMAGE} ${image})
endif()
