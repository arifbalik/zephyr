/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef STM32MP1_LOADER_H_
#define STM32MP1_LOADER_H_

#include <stdint.h>

/*
 * STM32 image header: version 2.0 on STM32MP13. The version 1.0 header of
 * STM32MP15 has the same fields but is 256 bytes long.
 */
#define HDR_SIZE 512U

struct image {
	uint8_t hdr[HDR_SIZE];
	uint32_t received;
	uint32_t len;
	uint32_t load;
	uint32_t entry;
};

/* Fill len, load and entry from hdr; fails if the image does not fit the DDR */
int image_parse_header(struct image *img);

/* Compare the checksum of the loaded image with the header */
int image_check(const struct image *img);

int sd_load(struct image *img);

int usb_load(struct image *img);

#endif /* STM32MP1_LOADER_H_ */
