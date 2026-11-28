/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* STM32MP13 USBPHYC driver */
#define DT_DRV_COMPAT st_stm32mp13_usbphyc /* Unused; defined for grep-ability */

#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/stm32_clock_control.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include "stm32_usb_common.h"

struct stm32mp13_usbphyc_config {
	/* PHY PLL input clock gate */
	struct stm32_pclken gatecfg;

	/* PHY PLL input clock mux */
	struct stm32_pclken muxcfg;
};

static const struct device *rcc = DEVICE_DT_GET(STM32_CLOCK_CONTROL_NODE);

/*
 * The USB HAL programs the PHY PLL from the PLL input clock rate,
 * which it reads back from RCC: only the clocks are set up here.
 */
static int stm32mp13_usbphyc_enable(const struct stm32_usb_phy *phy)
{
	const struct stm32mp13_usbphyc_config *cfg = phy->pcfg;
	int res;

	res = clock_control_configure(rcc, (clock_control_subsys_t)&cfg->muxcfg, NULL);
	if (res != 0) {
		return res;
	}

	return clock_control_on(rcc, (clock_control_subsys_t)&cfg->gatecfg);
}

static int stm32mp13_usbphyc_disable(const struct stm32_usb_phy *phy)
{
	const struct stm32mp13_usbphyc_config *cfg = phy->pcfg;

	return clock_control_off(rcc, (clock_control_subsys_t)&cfg->gatecfg);
}

#define DEFINE_USBPHYC_MP13(usb_node, phy_node)							\
	static const struct stm32mp13_usbphyc_config CONCAT(phy, DT_DEP_ORD(phy_node), _cfg) = {\
		.gatecfg = STM32_DT_CLOCK_INFO_BY_NAME(phy_node, gate),				\
		.muxcfg = STM32_DT_CLOCK_INFO_BY_NAME(phy_node, mux),				\
	};											\
	const struct stm32_usb_phy USB_STM32_PHY_PSEUDODEV_NAME(usb_node) = {			\
		.enable = stm32mp13_usbphyc_enable,						\
		.disable = stm32mp13_usbphyc_disable,						\
		.pcfg = &CONCAT(phy, DT_DEP_ORD(phy_node), _cfg),				\
	};

/*
 * Iterate all USB nodes and instantiate PHY when appropriate.
 * We could implement a stricter check but this should suffice
 * since this pseudo-driver is only compiled for STM32MP13 series.
 */
#define _FOREACH_NODE(usb_node)									\
	IF_ENABLED(USB_STM32_NODE_PHY_IS_EMBEDDED_HS(usb_node),					\
		(DEFINE_USBPHYC_MP13(usb_node, USB_STM32_PHY(usb_node))))
#define _FOREACH_COMPAT(compat) DT_FOREACH_STATUS_OKAY(compat, _FOREACH_NODE)
FOR_EACH(_FOREACH_COMPAT, (), STM32_USB_COMPATIBLES)
