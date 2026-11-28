/*
 * Copyright (c) 2025 STMicroelectronics
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief System/hardware module for STM32MP13 processor
 */

#include <zephyr/arch/arm/mmu/arm_mmu.h>
#include <zephyr/device.h>
#include <zephyr/drivers/interrupt_controller/gic.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/linker/linker-defs.h>

#include <stm32_ll_bus.h>
#include <cmsis_core.h>

#define VECTOR_ADDRESS ((uintptr_t)_vector_start)

#define GICC_CTLR_FIQEN BIT(3)

/* TZC-400 region 0 covers the whole DDR; the SoC has one filter */
#define TZC_FILTER0          BIT(0)
#define TZC_GATE_OPEN_STAT0  BIT(16)
#define TZC_REGION_S_RDWR    (BIT(31) | BIT(30))
#define TZC_REGION_NSAID_ALL 0xFFFFFFFFU

static void gic_secure_group_init(void)
{
	/* GIC driver only sets the SPIs to group 0, assign also SGIs and PPIs to group 0 */
	sys_write32(0U, GICD_IGROUPRn);

	/* Group 0 is signaled as FIQ when FIQEn is set, Zephyr only handles IRQ */
	sys_write32(sys_read32(GICC_CTLR) & ~GICC_CTLR_FIQEN, GICC_CTLR);
}

/* Let every bus master, secure or not, access the DDR */
static void ddr_firewall_open(void)
{
	LL_APB5_GRP1_EnableClock(LL_APB5_GRP1_PERIPH_TZC);

	TZC->GATE_KEEPER = 0U;
	TZC->REG_ID_ACCESSO = TZC_REGION_NSAID_ALL;
	TZC->REG_ATTRIBUTESO = TZC_REGION_S_RDWR | TZC_FILTER0;
	TZC->GATE_KEEPER = TZC_FILTER0;
	while ((TZC->GATE_KEEPER & TZC_GATE_OPEN_STAT0) == 0U) {
	}
}

void relocate_vector_table(void)
{
	write_sctlr(read_sctlr() & ~HIVECS);
	write_vbar(VECTOR_ADDRESS & VBAR_MASK);
	barrier_isync_fence_full();
}

/**
 * @brief Perform basic hardware initialization at boot.
 *
 * This needs to be run from the very beginning.
 */

void soc_early_init_hook(void)
{
	/* Update CMSIS SystemCoreClock variable (HCLK) */
	SystemCoreClock = 1000000000U;

	/* Clear TE bit to take exceptions in Thumb mode to fix the DDR init */
	write_sctlr(read_sctlr() & ~SCTLR_TE_Msk);

	/* Clear A bit in SCTLR to disable alignment check */
	write_sctlr(read_sctlr() & ~SCTLR_A_Msk);
	barrier_isync_fence_full();

	/*
	 * STM32MP13 makes Zephyr run in secure mode only. In these conditions,
	 * unconditionally set all GIC interrupts as part of group 0 (secure).
	 */
	gic_secure_group_init();

	/* An image that brings up the DDR also opens the DDR firewall for it */
	if (DT_HAS_COMPAT_STATUS_OKAY(st_stm32mp13_ddr)) {
		ddr_firewall_open();
	}
}

static const struct arm_mmu_region mmu_regions[] = {
	MMU_REGION_FLAT_ENTRY("APB1", 0x40000000, 0x19400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("APB2", 0x44000000, 0x14000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("AHB2", 0x48000000, 0x1040000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("APB6", 0x4C000000, 0xC400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("AHB4", 0x50000000, 0xD400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("APB3", 0x50020000, 0xA400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("DEBUG APB", 0x50080000, 0x5D000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("AHB5", 0x54000000, 0x8000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("AXIMC", 0x57000000, 0x100000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("AHB6", 0x58000000, 0x10000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("APB4", 0x5A000000, 0x7400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("APB5", 0x5C000000, 0xA400, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("GIC", 0xA0021000, 0x7000, MPERM_R | MPERM_W | MT_DEVICE),

	MMU_REGION_FLAT_ENTRY("vectors", VECTOR_ADDRESS, 0x1000, MPERM_R | MPERM_X | MT_NORMAL),

#if DT_HAS_COMPAT_STATUS_OKAY(st_stm32mp13_ddr)
	/*
	 * The image brings up the DDR and runs from elsewhere. The DDR tests of
	 * the HAL write up to 0xE0000000: map the whole 1 GiB DDR window, as
	 * TF-A does for them, normal and not cacheable, in 1 MiB sections. It
	 * takes the place of the DAPBUS range.
	 */
	MMU_REGION_FLAT_ENTRY("DDR", 0xC0000000, 0x40000000,
			      MPERM_R | MPERM_W | MT_NORMAL | MATTR_MAY_MAP_L1_SECTION),
#else
	MMU_REGION_FLAT_ENTRY("DAPBUS", 0xE0080000, 0x5D000, MPERM_R | MPERM_W | MT_DEVICE),
#endif
};

const struct arm_mmu_config mmu_config = {
	.num_regions = ARRAY_SIZE(mmu_regions),
	.mmu_regions = mmu_regions,
};
