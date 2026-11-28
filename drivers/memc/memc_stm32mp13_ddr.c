/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT st_stm32mp13_ddr

#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/stm32_clock_control.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/logging/log.h>
#include <soc.h>

#include <stm32mp13xx_hal.h>

LOG_MODULE_REGISTER(memc_stm32mp13_ddr, CONFIG_MEMC_LOG_LEVEL);

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) == 1, "only one DDR controller");
/* The HAL DDR driver uses its own register addresses */
BUILD_ASSERT(DT_INST_REG_ADDR_BY_NAME(0, ctrl) == DDRCTRL_BASE, "unexpected DDRCTRL address");
BUILD_ASSERT(DT_INST_REG_ADDR_BY_NAME(0, phy) == DDRPHYC_BASE, "unexpected DDRPHYC address");
/* The initialization resets the DDR and its tests overwrite it */
BUILD_ASSERT(CONFIG_SRAM_BASE_ADDRESS < DRAM_MEM_BASE && CONFIG_FLASH_BASE_ADDRESS < DRAM_MEM_BASE,
	     "an image that runs from DDR cannot initialize it");

#define DDR_SUPPLY(prop)                                                                           \
	COND_CODE_1(DT_INST_NODE_HAS_PROP(0, prop), (DEVICE_DT_GET(DT_INST_PHANDLE(0, prop))),     \
		    (NULL))

struct memc_stm32mp13_ddr_config {
	struct stm32_pclken pclken;
	const struct device *vdd;
	const struct device *vref;
};

static int memc_stm32mp13_ddr_init(const struct device *dev)
{
	const struct memc_stm32mp13_ddr_config *config = dev->config;
	DDR_InitTypeDef ddr = {0};
	int ret;

	/* Power-up order of TF-A: VDD, then VREF */
	if (config->vdd != NULL) {
		ret = regulator_enable(config->vdd);
		if (ret < 0) {
			return ret;
		}
	}

	if (config->vref != NULL) {
		ret = regulator_enable(config->vref);
		if (ret < 0) {
			return ret;
		}
	}

	ret = clock_control_on(DEVICE_DT_GET(STM32_CLOCK_CONTROL_NODE),
			       (clock_control_subsys_t)&config->pclken);
	if (ret < 0) {
		return ret;
	}

	/* Trains the DDR, then tests its data bus, address bus and size */
	if (HAL_DDR_Init(&ddr) != HAL_OK) {
		LOG_ERR("DDR initialization failed");
		return -EIO;
	}

	return 0;
}

static const struct memc_stm32mp13_ddr_config config = {
	.pclken = STM32_DT_INST_CLOCK_INFO(0),
	.vdd = DDR_SUPPLY(vdd_supply),
	.vref = DDR_SUPPLY(vref_supply),
};

DEVICE_DT_INST_DEFINE(0, memc_stm32mp13_ddr_init, NULL, NULL, &config, POST_KERNEL,
		      CONFIG_MEMC_STM32MP13_DDR_INIT_PRIORITY, NULL);
