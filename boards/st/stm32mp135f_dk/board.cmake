# Copyright (c) 2025 STMicroelectronics
# SPDX-License-Identifier: Apache-2.0

# dfu-util sends the image with its STM32 header
set_property(TARGET runners_yaml_props_target PROPERTY bin_file ${CONFIG_KERNEL_BIN_NAME}.stm32)

if(CONFIG_BOARD_STM32MP135F_DK_STM32MP135FXX_SYSRAM)
  # Boot ROM USB DFU: it runs the image on a detach request
  board_runner_args(dfu-util "--pid=0483:df11" "--alt=0" "--detach")
  include(${ZEPHYR_BASE}/boards/common/dfu-util.board.cmake)
else()
  # Sysbuild sets dfu-util when it builds the STM32MP1 loader for the image
  zephyr_get(BOARD_FLASH_RUNNER SYSBUILD LOCAL)
endif()

include(${ZEPHYR_BASE}/boards/common/openocd-stm32.board.cmake)

board_runner_args(openocd "--config=${BOARD_DIR}/support/openocd.cfg")

if(NOT CONFIG_BOARD_STM32MP135F_DK_STM32MP135FXX_SYSRAM)
  # USB DFU of a loader running from SYSRAM: it runs the image once downloaded
  board_runner_args(dfu-util "--pid=2fe3:ffff" "--alt=0")
  include(${ZEPHYR_BASE}/boards/common/dfu-util.board.cmake)
endif()
