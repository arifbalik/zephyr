/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * First-stage loader for the STM32MP1 series: the Boot ROM runs it from
 * SYSRAM; the DDR driver has initialized the DDR when main() runs. The loader copies a
 * Zephyr image with an STM32 header into DDR, from the SD card or over USB
 * DFU, and jumps to it.
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/arch/arm/cortex_a_r/lib_helpers.h>
#include <zephyr/cache.h>
#include <zephyr/sys/byteorder.h>

#include <soc.h>

#include "loader.h"

#define HDR_CHECKSUM 68U
#define HDR_LENGTH   76U
#define HDR_ENTRY    80U
#define HDR_LOAD     88U

#define DDR_START DT_REG_ADDR(DT_NODELABEL(ddr_code))
#define DDR_END   (DT_REG_ADDR(DT_NODELABEL(ddr_data)) + DT_REG_SIZE(DT_NODELABEL(ddr_data)))

/* An SD card read may fill one partial sector past the end of the image */
#define SLACK 512U

int image_parse_header(struct image *img)
{
	if (memcmp(img->hdr, "STM2", 4) != 0) {
		printk("loader: no STM32 header\n");
		return -EINVAL;
	}

	img->len = sys_get_le32(&img->hdr[HDR_LENGTH]);
	img->entry = sys_get_le32(&img->hdr[HDR_ENTRY]);
	img->load = sys_get_le32(&img->hdr[HDR_LOAD]);

	if ((img->load < DDR_START) || (img->load >= DDR_END) ||
	    (img->len > DDR_END - img->load - SLACK) || (img->entry < img->load) ||
	    (img->entry >= img->load + img->len)) {
		printk("loader: image of %u bytes at 0x%x, entry 0x%x, does not fit the DDR\n",
		       img->len, img->load, img->entry);
		return -EINVAL;
	}

	return 0;
}

int image_check(const struct image *img)
{
	const uint8_t *data = (const uint8_t *)img->load;
	uint32_t sum = 0U;

	for (uint32_t i = 0U; i < img->len; i++) {
		sum += data[i];
	}

	if (sum != sys_get_le32(&img->hdr[HDR_CHECKSUM])) {
		printk("loader: bad image checksum\n");
		return -EINVAL;
	}

	printk("loader: %u bytes at 0x%x, entry 0x%x\n", img->len, img->load, img->entry);

	return 0;
}

static FUNC_NORETURN void image_start(const struct image *img)
{
	printk("loader: starting the image\n\n");

	(void)arch_irq_lock();
	write_cntv_ctl(0);
	sys_cache_data_flush_and_invd_all();

	/* Code and stack are identity-mapped, so execution goes on with the MMU off */
	__asm__ volatile("mrc p15, 0, r1, c1, c0, 0\n" /* SCTLR */
			 "bic r1, r1, #0x1\n"          /* M: MMU */
			 "bic r1, r1, #0x4\n"          /* C: data cache */
			 "bic r1, r1, #0x1000\n"       /* I: instruction cache */
			 "mcr p15, 0, r1, c1, c0, 0\n"
			 "isb\n"
			 "mov r1, #0\n"
			 "mcr p15, 0, r1, c7, c5, 0\n" /* ICIALLU */
			 "mcr p15, 0, r1, c7, c5, 6\n" /* BPIALL */
			 "mcr p15, 0, r1, c8, c7, 0\n" /* TLBIALL */
			 "dsb\n"
			 "isb\n"
			 "mov r0, #0\n"               /* no Boot ROM boot context */
			 "bx %0\n"
			 :
			 : "r"(img->entry)
			 : "r0", "r1", "memory");

	CODE_UNREACHABLE;
}

int main(void)
{
	static struct image image;
	uint16_t boot_itf = stm32mp1_boot_interface();
	/* The Boot ROM loaded the loader over USB DFU or UART */
	bool serial_boot =
		(boot_itf == STM32MP1_BOOT_ITF_USB) || (boot_itf == STM32MP1_BOOT_ITF_UART);

	if (IS_ENABLED(CONFIG_STM32MP1_LOADER_SD) && !serial_boot && (sd_load(&image) == 0)) {
		image_start(&image);
	}

	if (IS_ENABLED(CONFIG_STM32MP1_LOADER_USB) && (usb_load(&image) == 0)) {
		image_start(&image);
	}

	printk("loader: no image to start\n");

	return 0;
}
