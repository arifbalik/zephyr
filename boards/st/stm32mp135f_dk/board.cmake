# Copyright (c) 2025 STMicroelectronics
# SPDX-License-Identifier: Apache-2.0

if(CONFIG_BUILD_WITH_TFA)
  # TF-A BL2 from the microSD card, or from the host over USB or UART in serial
  # boot, with Zephyr as BL32: TF-A has no SP_min on STM32MP13, AARCH32_SP=optee
  # lets BL2 start a BL32. fiptool packs the FIP (soc/st/stm32/stm32mp13x).
  set(TFA_PLAT "stm32mp1")
  set(TFA_EXTRA_ARGS
    "ARCH=aarch32;ARM_ARCH_MAJOR=7;STM32MP13=1;STM32MP15=0;AARCH32_SP=optee"
    "DTB_FILE_NAME=stm32mp135f-dk.dtb;STM32MP_SDMMC=1"
    "STM32MP_USB_PROGRAMMER=1;STM32MP_UART_PROGRAMMER=1"
    "fiptool"
  )

  # TF-A links through gcc with -Wl,-dT by default. The Zephyr SDK gcc then adds
  # -Tpicolibc.ld, which replaces the TF-A linker script: link with ld instead.
  list(APPEND TFA_EXTRA_ARGS "LD=${CROSS_COMPILE}ld.bfd")

  # Serial boot (SW1 to 000) over USB: the Boot ROM takes BL2 in partition 0x01
  # and starts it, then BL2 takes the FIP in partition 0x03 and boots it on a
  # DFU detach request.
  if(CONFIG_TFA_MAKE_BUILD_TYPE_DEBUG)
    set(tfa_build_type debug)
  else()
    set(tfa_build_type release)
  endif()
  set(tfa_bl2 ${CMAKE_BINARY_DIR}/tfa/${TFA_PLAT}/${tfa_build_type}/tf-a-stm32mp135f-dk.stm32)
  set_property(TARGET runners_yaml_props_target PROPERTY bin_file fip.bin)
  board_runner_args(stm32cubeprogrammer "--port=usb1" "--tool-opt=-d ${tfa_bl2} 0x01 -s 0x01"
                    "--download-address=0x03" "--download-modifiers=-detach" "--no-reset"
  )
  include(${ZEPHYR_BASE}/boards/common/stm32cubeprogrammer.board.cmake)
endif()

board_runner_args(openocd "--config=${BOARD_DIR}/support/openocd.cfg")

# A reset would lose the DDR configuration, so the configuration has none
board_runner_args(openocd "--cmd-reset-halt=halt")

# west debug loads the image over the one that runs, with the DDR that the boot
# stage before Zephyr initialized: turn off the MMU and the caches first, then
# start from the entry point in SVC mode with interrupts masked.
board_runner_args(openocd "--no-load"
                  "--gdb-pre-debug=monitor stm32mp13x_restart_prepare"
                  "--gdb-pre-debug=load" "--gdb-pre-debug=set $cpsr = 0x1d3"
)

include(${ZEPHYR_BASE}/boards/common/openocd-stm32.board.cmake)
