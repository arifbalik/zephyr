/*
 * Copyright (c) 2025 STMicroelectronics
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <soc.h>
#include <stm32_bitops.h>

#include <stm32_ll_bus.h>
#include <stm32_ll_pwr.h>
#include <stm32_ll_rcc.h>
#include <stm32_ll_system.h>
#include <stm32_ll_utils.h>

#include <zephyr/arch/cpu.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/stm32_clock_control.h>
#include <zephyr/sys/util.h>

/** Offset between RCC_MP_xxxENSETR and RCC_MP_xxxENCLRR registers */
#define RCC_CLR_OFFSET		0x4

/** @brief Verifies clock is part of active clock configuration */
int enabled_clock(uint32_t src_clk)
{
	if ((src_clk == STM32_SRC_HSE && IS_ENABLED(STM32_HSE_ENABLED)) ||
	    (src_clk == STM32_SRC_HSI && IS_ENABLED(STM32_HSI_ENABLED)) ||
	    (src_clk == STM32_SRC_LSE && IS_ENABLED(STM32_LSE_ENABLED)) ||
	    (src_clk == STM32_SRC_LSI && IS_ENABLED(STM32_LSI_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL1_P && IS_ENABLED(STM32_PLL_P_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL2_P && IS_ENABLED(STM32_PLL2_P_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL2_Q && IS_ENABLED(STM32_PLL2_Q_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL2_R && IS_ENABLED(STM32_PLL2_R_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL3_P && IS_ENABLED(STM32_PLL3_P_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL3_Q && IS_ENABLED(STM32_PLL3_Q_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL3_R && IS_ENABLED(STM32_PLL3_R_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL4_P && IS_ENABLED(STM32_PLL4_P_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL4_Q && IS_ENABLED(STM32_PLL4_Q_ENABLED)) ||
	    (src_clk == STM32_SRC_PLL4_R && IS_ENABLED(STM32_PLL4_R_ENABLED)) ||
	    (src_clk == STM32_SRC_TIMPCLK1) ||
	    (src_clk == STM32_SRC_TIMPCLK2) ||
	    (src_clk == STM32_SRC_TIMPCLK6)) {
		return 0;
	}

	return -ENOTSUP;
}

static int stm32_clock_control_configure(const struct device *dev,
					 clock_control_subsys_t sub_system, void *data);

static int stm32_clock_control_on(const struct device *dev, clock_control_subsys_t sub_system)
{
	struct stm32_pclken *pclken = (struct stm32_pclken *)sub_system;
	volatile int temp;

	if (!IN_RANGE(pclken->bus, STM32_PERIPH_BUS_MIN, STM32_PERIPH_BUS_MAX)) {
		/* Source selection entry: apply it instead of toggling a gate */
		return stm32_clock_control_configure(dev, sub_system, NULL);
	}

	/* STM32MP13 has EN_SET registers - no need for RMW */
	sys_write32(pclken->enr, DT_REG_ADDR(DT_NODELABEL(rcc)) + pclken->bus);
	/* Ensure that the write operation is completed */
	temp = sys_read32(DT_REG_ADDR(DT_NODELABEL(rcc)) + pclken->bus);
	(void)temp;

	return 0;
}

static int stm32_clock_control_off(const struct device *dev, clock_control_subsys_t sub_system)
{
	struct stm32_pclken *pclken = (struct stm32_pclken *)sub_system;
	volatile int temp;

	ARG_UNUSED(dev);

	if (!IN_RANGE(pclken->bus, STM32_PERIPH_BUS_MIN, STM32_PERIPH_BUS_MAX)) {
		/* Attempt to toggle a wrong periph clock bit */
		return -ENOTSUP;
	}

	/* STM32MP13 has EN_CLR register at pclken->bus + RCC_CLR_OFFSET - no need for RMW */
	sys_write32(pclken->enr, DT_REG_ADDR(DT_NODELABEL(rcc)) + pclken->bus + RCC_CLR_OFFSET);
	/* Ensure that the write operation is completed */
	temp = sys_read32(DT_REG_ADDR(DT_NODELABEL(rcc)) + pclken->bus + RCC_CLR_OFFSET);
	(void)temp;

	return 0;
}

static int stm32_clock_control_configure(const struct device *dev,
					 clock_control_subsys_t sub_system,
					 void *data)
{
	struct stm32_pclken *pclken = (struct stm32_pclken *)(sub_system);
	uint32_t enr = pclken->enr;
	uint32_t reg = STM32_DT_CLKSEL_REG_GET(enr);
	uint32_t shift = STM32_DT_CLKSEL_SHIFT_GET(enr);
	int err;

	ARG_UNUSED(dev);
	ARG_UNUSED(data);

	err = enabled_clock(pclken->bus);
	if (err < 0) {
		/* Attempt to configure a src clock not available or not valid */
		return err;
	}

	if (pclken->enr == NO_SEL) {
		/* Domain clock is fixed. Nothing to set. Exit */
		return 0;
	}

	stm32_reg_modify_bits((uint32_t *)(DT_REG_ADDR(DT_NODELABEL(rcc)) + reg),
			      STM32_DT_CLKSEL_MASK_GET(enr) << shift,
			      STM32_DT_CLKSEL_VAL_GET(enr) << shift);

	return 0;
}

static int stm32_clock_control_get_eth_rate(uint32_t eth_source, uint32_t *rate)
{
	uint32_t eth_rate = LL_RCC_GetETHClockFreq(eth_source);

	if (eth_rate == LL_RCC_PERIPH_FREQUENCY_NO) {
		return -EIO;
	}

	*rate = eth_rate;

	return 0;
}

/*
 * Rates of the domain clocks of the ethernet controllers: the kernel clock
 * selectors and the PTP dividers, which divide the kernel clock by their
 * value plus one, all live in ETH12CKSELR.
 */
static int stm32_clock_control_get_eth_domain_rate(uint32_t enr, uint32_t *rate)
{
	uint32_t ptp_div;
	int ret;

	if (STM32_DT_CLKSEL_REG_GET(enr) != ETH12CKSELR_REG) {
		return -ENOTSUP;
	}

	switch (STM32_DT_CLKSEL_SHIFT_GET(enr)) {
	case RCC_ETH12CKSELR_ETH1SRC_Pos:
		return stm32_clock_control_get_eth_rate(LL_RCC_ETH1_CLKSOURCE, rate);
	case RCC_ETH12CKSELR_ETH2SRC_Pos:
		return stm32_clock_control_get_eth_rate(LL_RCC_ETH2_CLKSOURCE, rate);
	case RCC_ETH12CKSELR_ETH1PTPDIV_Pos:
		ret = stm32_clock_control_get_eth_rate(LL_RCC_ETH1_CLKSOURCE, rate);
		ptp_div = READ_BIT(RCC->ETH12CKSELR, RCC_ETH12CKSELR_ETH1PTPDIV) >>
			  RCC_ETH12CKSELR_ETH1PTPDIV_Pos;
		break;
	case RCC_ETH12CKSELR_ETH2PTPDIV_Pos:
		ret = stm32_clock_control_get_eth_rate(LL_RCC_ETH2_CLKSOURCE, rate);
		ptp_div = READ_BIT(RCC->ETH12CKSELR, RCC_ETH12CKSELR_ETH2PTPDIV) >>
			  RCC_ETH12CKSELR_ETH2PTPDIV_Pos;
		break;
	default:
		return -ENOTSUP;
	}

	if (ret == 0) {
		*rate /= ptp_div + 1;
	}

	return ret;
}

static int stm32_clock_control_get_subsys_rate(const struct device *dev,
					       clock_control_subsys_t sub_system, uint32_t *rate)
{
	struct stm32_pclken *pclken = (struct stm32_pclken *)sub_system;
	LL_RCC_ClocksTypeDef clocks;

	ARG_UNUSED(dev);

	switch (pclken->bus) {
	case STM32_CLOCK_BUS_APB1:
		switch (pclken->enr) {
		case LL_APB1_GRP1_PERIPH_UART4:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_UART4_CLKSOURCE);
			break;
		case LL_APB1_GRP1_PERIPH_USART3:
		case LL_APB1_GRP1_PERIPH_UART5:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_USART35_CLKSOURCE);
			break;
		case LL_APB1_GRP1_PERIPH_UART7:
		case LL_APB1_GRP1_PERIPH_UART8:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_UART78_CLKSOURCE);
			break;
		case LL_APB1_GRP1_PERIPH_I2C1:
		case LL_APB1_GRP1_PERIPH_I2C2:
			*rate = LL_RCC_GetI2CClockFreq(LL_RCC_I2C12_CLKSOURCE);
			break;
		case LL_APB1_GRP1_PERIPH_SPI2:
			*rate = LL_RCC_GetSPIClockFreq(LL_RCC_SPI23_CLKSOURCE);
			break;
		case LL_APB1_GRP1_PERIPH_SPI3:
			*rate = LL_RCC_GetSPIClockFreq(LL_RCC_SPI23_CLKSOURCE);
			break;
		default:
			return -ENOTSUP;
		}
		break;
	case STM32_CLOCK_BUS_APB2:
		switch (pclken->enr) {
		case LL_APB2_GRP1_PERIPH_SPI1:
			*rate = LL_RCC_GetSPIClockFreq(LL_RCC_SPI1_CLKSOURCE);
			break;
		case LL_APB2_GRP1_PERIPH_USART6:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_USART6_CLKSOURCE);
			break;
		default:
			return -ENOTSUP;
		}
		break;
	case STM32_CLOCK_BUS_APB5:
		switch (pclken->enr) {
		case LL_APB5_GRP1_PERIPH_BSEC: {
			LL_RCC_ClocksTypeDef rcc_clocks;

			LL_RCC_GetSystemClocksFreq(&rcc_clocks);
			*rate = rcc_clocks.PCLK5_Frequency;
			break;
		}
		default:
			return -ENOTSUP;
		}
		break;
	case STM32_CLOCK_BUS_APB6:
		switch (pclken->enr) {
		case LL_APB6_GRP1_PERIPH_USART1:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_USART1_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_USART2:
			*rate = LL_RCC_GetUARTClockFreq(LL_RCC_USART2_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_I2C3:
			*rate = LL_RCC_GetI2CClockFreq(LL_RCC_I2C3_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_I2C4:
			*rate = LL_RCC_GetI2CClockFreq(LL_RCC_I2C4_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_I2C5:
			*rate = LL_RCC_GetI2CClockFreq(LL_RCC_I2C5_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_SPI4:
			*rate = LL_RCC_GetSPIClockFreq(LL_RCC_SPI4_CLKSOURCE);
			break;
		case LL_APB6_GRP1_PERIPH_SPI5:
			*rate = LL_RCC_GetSPIClockFreq(LL_RCC_SPI5_CLKSOURCE);
			break;
		default:
			return -ENOTSUP;
		}
		break;
	case STM32_CLOCK_BUS_AHB6:
		switch (pclken->enr) {
		case LL_AHB6_GRP1_PERIPH_ETH1MAC:
		case LL_AHB6_GRP1_PERIPH_ETH2MAC:
			LL_RCC_GetSystemClocksFreq(&clocks);
			*rate = clocks.HCLK6_Frequency;
			break;
		case LL_AHB6_GRP1_PERIPH_ETH1CK:
			return stm32_clock_control_get_eth_rate(LL_RCC_ETH1_CLKSOURCE, rate);
		case LL_AHB6_GRP1_PERIPH_ETH2CK:
			return stm32_clock_control_get_eth_rate(LL_RCC_ETH2_CLKSOURCE, rate);
		default:
			return -ENOTSUP;
		}
		break;
	case STM32_SRC_PLL3_Q:
	case STM32_SRC_PLL4_P:
		return stm32_clock_control_get_eth_domain_rate(pclken->enr, rate);
	case STM32_SRC_TIMPCLK1:
		*rate = LL_RCC_GetTIMGClockFreq(LL_RCC_TIMG1PRES);
		break;
	case STM32_SRC_TIMPCLK2:
		*rate = LL_RCC_GetTIMGClockFreq(LL_RCC_TIMG2PRES);
		break;
	case STM32_SRC_TIMPCLK6:
		*rate = LL_RCC_GetTIMGClockFreq(LL_RCC_TIMG3PRES);
		break;
	default:
		return -ENOTSUP;
	}
	return 0;
}

static enum clock_control_status stm32_clock_control_get_status(const struct device *dev,
								clock_control_subsys_t sub_system)
{
	struct stm32_pclken *pclken = (struct stm32_pclken *)sub_system;

	ARG_UNUSED(dev);

	if (IN_RANGE(pclken->bus, STM32_PERIPH_BUS_MIN, STM32_PERIPH_BUS_MAX)) {
		/* Gated clocks */
		if ((sys_read32(DT_REG_ADDR(DT_NODELABEL(rcc)) + pclken->bus) & pclken->enr)
		    == pclken->enr) {
			return CLOCK_CONTROL_STATUS_ON;
		} else {
			return CLOCK_CONTROL_STATUS_OFF;
		}
	} else {
		/* Domain clock sources */
		if (enabled_clock(pclken->bus) == 0) {
			return CLOCK_CONTROL_STATUS_ON;
		} else {
			return CLOCK_CONTROL_STATUS_OFF;
		}
	}
}

static DEVICE_API(clock_control, stm32_clock_control_api) = {
	.on = stm32_clock_control_on,
	.off = stm32_clock_control_off,
	.get_rate = stm32_clock_control_get_subsys_rate,
	.configure = stm32_clock_control_configure,
	.get_status = stm32_clock_control_get_status,
};

static void set_up_fixed_clock_sources(void)
{
	if (IS_ENABLED(STM32_HSE_ENABLED)) {
		/* Enable HSE */
		LL_RCC_HSE_Enable();
		while (LL_RCC_HSE_IsReady() != 1) {
			/* Wait for HSE ready */
		}
	}

	if (IS_ENABLED(STM32_HSI_ENABLED)) {
		/* Enable HSI if not enabled */
		if (LL_RCC_HSI_IsReady() != 1) {
			/* Enable HSI */
			LL_RCC_HSI_Enable();
			while (LL_RCC_HSI_IsReady() != 1) {
			/* Wait for HSI ready */
			}
		}
	}
}

#define RCC_NODE DT_NODELABEL(rcc)

/*
 * The ready flag of the PLL reference, MPU, AXI and MLAHB source selections
 * and of the bus dividers is bit 31 of their register.
 */
#define RCC_SEL_DIV_RDY BIT(31)

/* Bus source or divider value meaning "leave as found" */
#define RCC_KEEP UINT32_MAX

/* Reference clock selection value of a clock node: HSI 0, HSE 1 for each PLL */
#define RCC_REF_SEL(node) (DT_SAME_NODE(node, DT_NODELABEL(clk_hse)) ? 1U : 0U)

/* Bus source selection: HSI 0, HSE 1 for each mux, pll_sel for its PLL */
#define RCC_BUS_SEL(prop, pll_node, pll_sel)						\
	COND_CODE_1(DT_NODE_HAS_PROP(RCC_NODE, prop),					\
		    ((DT_SAME_NODE(DT_PHANDLE(RCC_NODE, prop), pll_node) ? (pll_sel) :	\
		      RCC_REF_SEL(DT_PHANDLE(RCC_NODE, prop)))),			\
		    (RCC_KEEP))

/* AXIDIV holds the divider minus one, the other bus dividers its logarithm */
#define RCC_DIV_AXI									\
	COND_CODE_1(DT_NODE_HAS_PROP(RCC_NODE, axi_prescaler),				\
		    (DT_PROP(RCC_NODE, axi_prescaler) - 1U), (RCC_KEEP))

#define RCC_DIV_LOG2(prop)								\
	COND_CODE_1(DT_NODE_HAS_PROP(RCC_NODE, prop), (LOG2(DT_PROP(RCC_NODE, prop))),	\
		    (RCC_KEEP))

#if STM32_SYSCLK_SRC_PLL
#define MPU_SEL LL_RCC_MPU_CLKSOURCE_PLL1
#elif STM32_SYSCLK_SRC_HSE
#define MPU_SEL LL_RCC_MPU_CLKSOURCE_HSE
#elif STM32_SYSCLK_SRC_HSI
#define MPU_SEL LL_RCC_MPU_CLKSOURCE_HSI
#else
#define MPU_SEL RCC_KEEP
#endif

#define AXI_SEL   RCC_BUS_SEL(axi_clock_source, DT_NODELABEL(pll2), LL_RCC_AXISS_CLKSOURCE_PLL2)
#define MLAHB_SEL RCC_BUS_SEL(mlahb_clock_source, DT_NODELABEL(pll3), LL_RCC_MLAHBS_CLKSOURCE_PLL3)

/* Bus source used while the PLL feeding a bus is reprogrammed */
#define SAFE_SEL (IS_ENABLED(STM32_HSI_ENABLED) ? 0U : 1U)

BUILD_ASSERT(IS_ENABLED(STM32_HSI_ENABLED) || IS_ENABLED(STM32_HSE_ENABLED),
	     "STM32MP13 clock setup requires HSI or HSE");
BUILD_ASSERT(MPU_SEL != LL_RCC_MPU_CLKSOURCE_PLL1 || IS_ENABLED(STM32_PLL_P_ENABLED),
	     "MPU clock source PLL1 requires PLL1 div-p");
BUILD_ASSERT(AXI_SEL != LL_RCC_AXISS_CLKSOURCE_PLL2 || IS_ENABLED(STM32_PLL2_P_ENABLED),
	     "AXI clock source PLL2 requires PLL2 div-p");
BUILD_ASSERT(MLAHB_SEL != LL_RCC_MLAHBS_CLKSOURCE_PLL3 || IS_ENABLED(STM32_PLL3_P_ENABLED),
	     "MLAHB clock source PLL3 requires PLL3 div-p");

/* PLL1 to PLL4 share this register layout, starting at PLLxCR */
struct pll_regs {
	volatile uint32_t cr;
	volatile uint32_t cfgr1;
	volatile uint32_t cfgr2;
	volatile uint32_t fracr;
};

struct pll_config {
	struct pll_regs *regs;
	volatile uint32_t *ref_sel;
	bool enabled;
	uint32_t ref;
	uint32_t cfgr1;
	uint32_t cfgr2;
	uint32_t fracr;
	uint32_t outputs;
};

#define PLL_CFGR1_MASK (RCC_PLL1CFGR1_DIVN | RCC_PLL1CFGR1_DIVM1 | RCC_PLL3CFGR1_IFRGE)
#define PLL_CFGR2_MASK (RCC_PLL1CFGR2_DIVP | RCC_PLL1CFGR2_DIVQ | RCC_PLL1CFGR2_DIVR)
#define PLL_OUTPUTS    (RCC_PLL1CR_DIVPEN | RCC_PLL1CR_DIVQEN | RCC_PLL1CR_DIVREN)

/* PLL3 and PLL4 input frequency range: 4 to 8 MHz, or 8 to 16 MHz */
#define PLL_IFRGE(node)									\
	((DT_PROP(DT_CLOCKS_CTLR(node), clock_frequency) / DT_PROP(node, div_m) >=	\
	  MHZ(8)) ? RCC_PLL3CFGR1_IFRGE_0 : 0U)

#define PLL_DIV(node, prop, pos) ((DT_PROP_OR(node, prop, 1) - 1U) << (pos))

#define PLL_OUT(node, prop, en) (DT_NODE_HAS_PROP(node, prop) ? (en) : 0U)

#define PLL_CONFIG_OKAY(node, ifrge)							\
	.enabled = true,								\
	.ref = RCC_REF_SEL(DT_CLOCKS_CTLR(node)),					\
	.cfgr1 = PLL_DIV(node, mul_n, RCC_PLL1CFGR1_DIVN_Pos) |				\
		 PLL_DIV(node, div_m, RCC_PLL1CFGR1_DIVM1_Pos) | (ifrge),		\
	.cfgr2 = PLL_DIV(node, div_p, RCC_PLL1CFGR2_DIVP_Pos) |				\
		 PLL_DIV(node, div_q, RCC_PLL1CFGR2_DIVQ_Pos) |				\
		 PLL_DIV(node, div_r, RCC_PLL1CFGR2_DIVR_Pos),				\
	.fracr = DT_PROP_OR(node, fracn, 0) << RCC_PLL1FRACR_FRACV_Pos,			\
	.outputs = PLL_OUT(node, div_p, RCC_PLL1CR_DIVPEN) |				\
		   PLL_OUT(node, div_q, RCC_PLL1CR_DIVQEN) |				\
		   PLL_OUT(node, div_r, RCC_PLL1CR_DIVREN),

#define PLL_CONFIG(n, sel_reg, ifrge)							\
	{										\
		.regs = (struct pll_regs *)&RCC->PLL##n##CR,				\
		.ref_sel = &RCC->sel_reg,						\
		COND_CODE_1(DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(pll##n)),		\
			    (PLL_CONFIG_OKAY(DT_NODELABEL(pll##n), ifrge(DT_NODELABEL(pll##n)))), \
			    ())								\
	}

#define PLL_NO_IFRGE(node) 0U

BUILD_ASSERT(!IS_ENABLED(STM32_PLL_ENABLED) || !IS_ENABLED(STM32_PLL2_ENABLED) ||
	     IS_ENABLED(STM32_PLL_SRC_HSE) == IS_ENABLED(STM32_PLL2_SRC_HSE),
	     "PLL1 and PLL2 share their reference clock");

static void set_sel_div(volatile uint32_t *reg, uint32_t mask, uint32_t val)
{
	if (val == RCC_KEEP) {
		return;
	}

	stm32_reg_modify_bits(reg, mask, val);
	while (stm32_reg_read_bits(reg, RCC_SEL_DIV_RDY) == 0U) {
	}
}

static bool pll_is_on(const struct pll_config *pll)
{
	return stm32_reg_read_bits(&pll->regs->cr, RCC_PLL1CR_PLLON) != 0U;
}

static bool pll_matches(const struct pll_config *pll)
{
	struct pll_regs *regs = pll->regs;

	return stm32_reg_read_bits(&regs->cr, RCC_PLL1CR_PLL1RDY) != 0U &&
	       stm32_reg_read_bits(pll->ref_sel, RCC_RCK12SELR_PLL12SRC) == pll->ref &&
	       stm32_reg_read_bits(&regs->cfgr1, PLL_CFGR1_MASK) == pll->cfgr1 &&
	       stm32_reg_read_bits(&regs->cfgr2, PLL_CFGR2_MASK) == pll->cfgr2 &&
	       stm32_reg_read_bits(&regs->fracr, RCC_PLL1FRACR_FRACV) == pll->fracr;
}

static void pll_off(const struct pll_config *pll)
{
	struct pll_regs *regs = pll->regs;

	stm32_reg_clear_bits(&regs->cr, PLL_OUTPUTS);
	stm32_reg_clear_bits(&regs->cr, RCC_PLL1CR_PLLON);
	while (stm32_reg_read_bits(&regs->cr, RCC_PLL1CR_PLL1RDY) != 0U) {
	}
}

static void pll_on(const struct pll_config *pll)
{
	struct pll_regs *regs = pll->regs;

	set_sel_div(pll->ref_sel, RCC_RCK12SELR_PLL12SRC, pll->ref);
	stm32_reg_modify_bits(&regs->cfgr1, PLL_CFGR1_MASK, pll->cfgr1);
	stm32_reg_modify_bits(&regs->cfgr2, PLL_CFGR2_MASK, pll->cfgr2);

	/* The fractional value is latched on the rising edge of FRACLE */
	stm32_reg_clear_bits(&regs->fracr, RCC_PLL1FRACR_FRACLE);
	stm32_reg_modify_bits(&regs->fracr, RCC_PLL1FRACR_FRACV, pll->fracr);
	stm32_reg_set_bits(&regs->fracr, RCC_PLL1FRACR_FRACLE);

	stm32_reg_clear_bits(&regs->cr, RCC_PLL1CR_SSCG_CTRL);
	stm32_reg_set_bits(&regs->cr, RCC_PLL1CR_PLLON);
	while (stm32_reg_read_bits(&regs->cr, RCC_PLL1CR_PLL1RDY) == 0U) {
	}
}

/*
 * Program the PLLs, bus sources and bus dividers described in devicetree.
 * An earlier boot stage may already run the PLLs and buses: a PLL whose
 * settings match is left running, so a bus or memory clocked from it is not
 * disturbed. A bus is moved to HSI (HSE without HSI) while its PLL is
 * reprogrammed and then switched to its devicetree source, or back to the
 * source it had when devicetree does not name one.
 */
static int stm32_clock_control_init(const struct device *dev)
{
	static const struct pll_config plls[] = {
		PLL_CONFIG(1, RCK12SELR, PLL_NO_IFRGE),
		PLL_CONFIG(2, RCK12SELR, PLL_NO_IFRGE),
		PLL_CONFIG(3, RCK3SELR, PLL_IFRGE),
		PLL_CONFIG(4, RCK4SELR, PLL_IFRGE),
	};
	bool update[ARRAY_SIZE(plls)];
	uint32_t mpu = LL_RCC_GetMPUClkSource();
	uint32_t axi = LL_RCC_GetAXISSClkSource();
	uint32_t mlahb = LL_RCC_GetMLAHBSClkSource();

	ARG_UNUSED(dev);

	set_up_fixed_clock_sources();

	for (size_t i = 0; i < ARRAY_SIZE(plls); i++) {
		update[i] = plls[i].enabled && !pll_matches(&plls[i]);
	}

	/* PLL1 and PLL2 must both be off to change their shared reference */
	for (size_t i = 0; i < 2; i++) {
		if (update[i] &&
		    stm32_reg_read_bits(&RCC->RCK12SELR, RCC_RCK12SELR_PLL12SRC) != plls[i].ref) {
			const struct pll_config *other = &plls[1 - i];

			if (!other->enabled && pll_is_on(other)) {
				return -EBUSY;
			}
			update[1 - i] = other->enabled;
		}
	}

	if (update[0] && (mpu == LL_RCC_MPU_CLKSOURCE_PLL1 || mpu == LL_RCC_MPU_CLKSOURCE_MPUDIV)) {
		set_sel_div(&RCC->MPCKSELR, RCC_MPCKSELR_MPUSRC, SAFE_SEL);
	}
	if (update[1] && axi == LL_RCC_AXISS_CLKSOURCE_PLL2) {
		set_sel_div(&RCC->ASSCKSELR, RCC_ASSCKSELR_AXISSRC, SAFE_SEL);
	}
	if (update[2] && mlahb == LL_RCC_MLAHBS_CLKSOURCE_PLL3) {
		set_sel_div(&RCC->MSSCKSELR, RCC_MSSCKSELR_MLAHBSSRC, SAFE_SEL);
	}

	for (size_t i = 0; i < ARRAY_SIZE(plls); i++) {
		if (update[i]) {
			pll_off(&plls[i]);
		}
	}

	for (size_t i = 0; i < ARRAY_SIZE(plls); i++) {
		if (update[i]) {
			pll_on(&plls[i]);
		}
		if (plls[i].enabled) {
			stm32_reg_set_bits(&plls[i].regs->cr, plls[i].outputs);
		}
	}

	set_sel_div(&RCC->AXIDIVR, RCC_AXIDIVR_AXIDIV, RCC_DIV_AXI);
	set_sel_div(&RCC->MLAHBDIVR, RCC_MLAHBDIVR_MLAHBDIV, RCC_DIV_LOG2(mlahb_prescaler));
	set_sel_div(&RCC->APB1DIVR, RCC_APB1DIVR_APB1DIV, RCC_DIV_LOG2(apb1_prescaler));
	set_sel_div(&RCC->APB2DIVR, RCC_APB2DIVR_APB2DIV, RCC_DIV_LOG2(apb2_prescaler));
	set_sel_div(&RCC->APB3DIVR, RCC_APB3DIVR_APB3DIV, RCC_DIV_LOG2(apb3_prescaler));
	set_sel_div(&RCC->APB4DIVR, RCC_APB4DIVR_APB4DIV, RCC_DIV_LOG2(apb4_prescaler));
	set_sel_div(&RCC->APB5DIVR, RCC_APB5DIVR_APB5DIV, RCC_DIV_LOG2(apb5_prescaler));
	set_sel_div(&RCC->APB6DIVR, RCC_APB6DIVR_APB6DIV, RCC_DIV_LOG2(apb6_prescaler));

	set_sel_div(&RCC->MPCKSELR, RCC_MPCKSELR_MPUSRC, MPU_SEL == RCC_KEEP ? mpu : MPU_SEL);
	set_sel_div(&RCC->ASSCKSELR, RCC_ASSCKSELR_AXISSRC, AXI_SEL == RCC_KEEP ? axi : AXI_SEL);
	set_sel_div(&RCC->MSSCKSELR, RCC_MSSCKSELR_MLAHBSSRC,
		    MLAHB_SEL == RCC_KEEP ? mlahb : MLAHB_SEL);

	return 0;
}

/**
 * @brief RCC device, note that priority is intentionally set to 1 so
 * that the device init runs just after SOC init
 */
DEVICE_DT_DEFINE(DT_NODELABEL(rcc),
		 stm32_clock_control_init,
		 NULL,
		 NULL, NULL,
		 PRE_KERNEL_1,
		 CONFIG_CLOCK_CONTROL_INIT_PRIORITY,
		 &stm32_clock_control_api);
