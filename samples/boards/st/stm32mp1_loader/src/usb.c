/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/usb/class/usbd_dfu.h>
#include <zephyr/usb/usbd.h>

#include "loader.h"

static struct image *dfu_image;

/* The first HDR_SIZE bytes are the header, the rest goes to the load address */
static int dfu_write(void *const priv, const uint32_t block, const uint16_t size,
		     const uint8_t buf[static CONFIG_USBD_DFU_TRANSFER_SIZE])
{
	struct image *img = dfu_image;
	uint16_t done = 0U;

	ARG_UNUSED(priv);

	if (block == 0U) {
		img->received = 0U;
	}

	if (img->received < HDR_SIZE) {
		done = MIN(size, HDR_SIZE - img->received);
		memcpy(&img->hdr[img->received], buf, done);
		img->received += done;

		if ((img->received == HDR_SIZE) && (image_parse_header(img) != 0)) {
			return -EINVAL;
		}
	}

	if (done < size) {
		uint32_t offset = img->received - HDR_SIZE;

		if (offset + (size - done) > img->len) {
			return -EFBIG;
		}

		memcpy((uint8_t *)img->load + offset, &buf[done], size - done);
		img->received += size - done;
	}

	return 0;
}

USBD_DFU_DEFINE_IMG(image, "image", NULL, NULL, dfu_write, NULL);

USBD_DEVICE_DEFINE(loader_usbd, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), 0x2fe3,
		   CONFIG_STM32MP1_LOADER_USB_PID);
USBD_DESC_LANG_DEFINE(loader_lang);
USBD_DESC_PRODUCT_DEFINE(loader_product, "STM32MP1 loader");
USBD_DESC_CONFIG_DEFINE(loader_hs_cfg_desc, "DFU HS");
USBD_DESC_CONFIG_DEFINE(loader_fs_cfg_desc, "DFU FS");
USBD_CONFIGURATION_DEFINE(loader_hs_config, 0, 100, &loader_hs_cfg_desc);
USBD_CONFIGURATION_DEFINE(loader_fs_config, 0, 100, &loader_fs_cfg_desc);

static K_SEM_DEFINE(download_done, 0, 1);

static void msg_cb(struct usbd_context *const ctx, const struct usbd_msg *const msg)
{
	ARG_UNUSED(ctx);

	if (msg->type == USBD_MSG_DFU_DOWNLOAD_COMPLETED) {
		k_sem_give(&download_done);
	}
}

static int add_speed(struct usbd_context *ctx, enum usbd_speed speed,
		     struct usbd_config_node *config)
{
	int err;

	err = usbd_add_configuration(ctx, speed, config);
	if (err == 0) {
		err = usbd_register_class(ctx, "dfu_dfu", speed, 1);
	}
	if (err == 0) {
		usbd_device_set_code_triple(ctx, speed, 0, 0, 0);
	}

	return err;
}

static int usb_start(struct usbd_context *ctx)
{
	int err;

	err = usbd_add_descriptor(ctx, &loader_lang);
	if (err == 0) {
		err = usbd_add_descriptor(ctx, &loader_product);
	}
	if ((err == 0) && (usbd_caps_speed(ctx) == USBD_SPEED_HS)) {
		err = add_speed(ctx, USBD_SPEED_HS, &loader_hs_config);
	}
	if (err == 0) {
		err = add_speed(ctx, USBD_SPEED_FS, &loader_fs_config);
	}
	if (err == 0) {
		err = usbd_msg_register_cb(ctx, msg_cb);
	}
	if (err == 0) {
		err = usbd_init(ctx);
	}
	if (err == 0) {
		err = usbd_enable(ctx);
	}

	return err;
}

int usb_load(struct image *img)
{
	int err;

	dfu_image = img;

	err = usb_start(&loader_usbd);
	if (err != 0) {
		printk("loader: USB device setup failed (%d)\n", err);
		return err;
	}

	printk("loader: waiting for an image over USB DFU\n");

	do {
		k_sem_take(&download_done, K_FOREVER);
	} while ((img->received != HDR_SIZE + img->len) || (image_check(img) != 0));

	/* Let the host read the last status before the device goes away */
	k_msleep(100);
	(void)usbd_disable(&loader_usbd);

	return 0;
}
