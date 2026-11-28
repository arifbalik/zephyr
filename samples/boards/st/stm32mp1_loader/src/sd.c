/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/storage/disk_access.h>
#include <zephyr/sys/byteorder.h>

#include "loader.h"

#define DISK        "SD"
#define SECTOR_SIZE 512U

/* GPT header and partition entry fields */
#define GPT_LBA         1U
#define GPT_ENTRIES_LBA 72U
#define GPT_NUM_ENTRIES 80U
#define GPT_ENTRY_SIZE  84U
#define GPT_ENTRY_FIRST 32U
#define GPT_ENTRY_NAME  56U
#define GPT_MAX_ENTRIES 128U

/* Largest block count of one read: the SDMMC data length counter */
#define MAX_READ_BLOCKS 65535U

/* The image payload starts at the sector after the header */
BUILD_ASSERT(HDR_SIZE == SECTOR_SIZE);

static bool gpt_name_matches(const uint8_t *name)
{
	const char *expected = CONFIG_STM32MP1_LOADER_PARTITION;
	size_t i;

	/* UTF-16LE, NUL terminated */
	for (i = 0; expected[i] != '\0'; i++) {
		if (sys_get_le16(&name[2U * i]) != (uint16_t)expected[i]) {
			return false;
		}
	}

	return sys_get_le16(&name[2U * i]) == 0U;
}

static int find_partition(uint8_t *sector, uint32_t *lba)
{
	uint32_t entries_lba, entries, entry_size;
	int err;

	err = disk_access_read(DISK, sector, GPT_LBA, 1);
	if (err != 0) {
		return err;
	}

	if (memcmp(sector, "EFI PART", 8) != 0) {
		printk("loader: no GPT on the SD card\n");
		return -ENOENT;
	}

	entries_lba = (uint32_t)sys_get_le64(&sector[GPT_ENTRIES_LBA]);
	entries = MIN(sys_get_le32(&sector[GPT_NUM_ENTRIES]), GPT_MAX_ENTRIES);
	entry_size = sys_get_le32(&sector[GPT_ENTRY_SIZE]);
	if ((entry_size < 128U) || ((SECTOR_SIZE % entry_size) != 0U)) {
		return -EINVAL;
	}

	for (uint32_t i = 0U; i < entries; i++) {
		uint32_t offset = (i * entry_size) % SECTOR_SIZE;

		if (offset == 0U) {
			err = disk_access_read(DISK, sector,
					       entries_lba + (i * entry_size) / SECTOR_SIZE, 1);
			if (err != 0) {
				return err;
			}
		}

		if (gpt_name_matches(&sector[offset + GPT_ENTRY_NAME])) {
			*lba = (uint32_t)sys_get_le64(&sector[offset + GPT_ENTRY_FIRST]);
			return 0;
		}
	}

	printk("loader: no \"%s\" partition on the SD card\n", CONFIG_STM32MP1_LOADER_PARTITION);

	return -ENOENT;
}

int sd_load(struct image *img)
{
	uint32_t lba, blocks;
	uint8_t *dst;
	int err;

	err = disk_access_init(DISK);
	if (err != 0) {
		printk("loader: no SD card (%d)\n", err);
		return err;
	}

	/* The header buffer doubles as the sector buffer for the GPT */
	err = find_partition(img->hdr, &lba);
	if (err != 0) {
		return err;
	}

	err = disk_access_read(DISK, img->hdr, lba, 1);
	if (err != 0) {
		return err;
	}

	err = image_parse_header(img);
	if (err != 0) {
		return err;
	}

	dst = (uint8_t *)img->load;
	lba++;
	for (uint32_t left = DIV_ROUND_UP(img->len, SECTOR_SIZE); left > 0U; left -= blocks) {
		blocks = MIN(left, MAX_READ_BLOCKS);
		err = disk_access_read(DISK, dst, lba, blocks);
		if (err != 0) {
			printk("loader: SD card read failed (%d)\n", err);
			return err;
		}
		dst += blocks * SECTOR_SIZE;
		lba += blocks;
	}

	return image_check(img);
}
