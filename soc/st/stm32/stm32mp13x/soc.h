/*
 * Copyright (c) 2025 STMicroelectronics
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _STM32MP13SOC_H_
#define _STM32MP13SOC_H_

#ifndef _ASMLANGUAGE

#include <stdint.h>

#include <stm32mp13xx.h>

/* Boot interfaces in the boot context of the Boot ROM */
#define STM32MP1_BOOT_ITF_NONE      0U
#define STM32MP1_BOOT_ITF_SD        1U
#define STM32MP1_BOOT_ITF_EMMC      2U
#define STM32MP1_BOOT_ITF_NAND_FMC  3U
#define STM32MP1_BOOT_ITF_NOR_QSPI  4U
#define STM32MP1_BOOT_ITF_UART      5U
#define STM32MP1_BOOT_ITF_USB       6U
#define STM32MP1_BOOT_ITF_NAND_QSPI 7U

/**
 * @brief Get the boot interface the Boot ROM loaded the image from.
 *
 * @return One of STM32MP1_BOOT_ITF_*. Only meaningful in an image the Boot
 *         ROM started; STM32MP1_BOOT_ITF_NONE when r0 held no boot context.
 */
uint16_t stm32mp1_boot_interface(void);

#endif /* !_ASMLANGUAGE */

#endif /* _STM32MP13SOC_H_ */
