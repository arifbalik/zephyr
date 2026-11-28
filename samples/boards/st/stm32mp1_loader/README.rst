.. zephyr:code-sample:: stm32mp1_loader
   :name: STM32MP1 first-stage loader
   :relevant-api: usbd_dfu disk_access_interface

   Load a Zephyr image into DDR from an SD card or over USB DFU and start it.

Overview
********

The STM32MP1 Boot ROM loads a first-stage image into SYSRAM, from the SD card or over USB DFU,
and runs it. This sample is such an image, built for the ``sysram`` variant of a board. It
supports the STM32MP13 series, whose SYSRAM is 128 KiB. The DDR memory controller driver
initializes the DDR before ``main()``. The loader then copies an application image with an STM32
header into DDR and jumps to it:

- When the Boot ROM loaded it from the SD card, it reads the image from the GPT partition named
  ``zephyr``.
- When the Boot ROM loaded it over USB DFU or UART, or the SD card holds no image, it presents a
  USB DFU device (``2fe3:ffff``) and starts the image once the download is complete.

The build of every STM32MP13 image writes ``zephyr.stm32``, the binary with the 512-byte STM32
image header (version 2.0) that the Boot ROM and this loader expect. The header holds the load
address, the entry point and a checksum.

Requirements
************

- :zephyr:board:`stm32mp135f_dk`
- ``dfu-util`` on the host for loading over USB
- ``sgdisk`` (gdisk) on the host for preparing an SD card

Building and running over USB
*****************************

Set the boot switches to serial boot (SW1 000) and connect the USB Type-C port (CN7) to the host.
Sysbuild builds the loader next to any application for the board and ``west flash`` sends both:
the loader to the Boot ROM, then the application to the loader.

.. zephyr-app-commands::
   :zephyr-app: samples/hello_world
   :board: stm32mp135f_dk
   :west-args: --sysbuild
   :goals: build flash

The console (ST-LINK virtual COM port, 115200 baud) shows:

.. code-block:: console

   loader: waiting for an image over USB DFU
   loader: 49356 bytes at 0xc0000000, entry 0xc0002904
   loader: starting the image

   *** Booting Zephyr OS build v4.5.0 ***
   Hello World! stm32mp135f_dk/stm32mp135fxx

Booting from the SD card
************************

The card needs a GPT with the loader in the partitions named ``fsbl1`` and ``fsbl2``, which the
Boot ROM reads, and the application in a partition named ``zephyr``; each partition holds the
``zephyr.stm32`` file of its image. An image of such a card:

.. code-block:: console

   truncate -s 64M sdcard.img
   sgdisk -o -a 1 -n 1:128:+256K -c 1:fsbl1 -n 2:0:+256K -c 2:fsbl2 \
          -n 3:0:+32M -c 3:zephyr sdcard.img
   dd if=build/stm32mp1_loader/zephyr/zephyr.stm32 of=sdcard.img seek=128 conv=notrunc
   dd if=build/stm32mp1_loader/zephyr/zephyr.stm32 of=sdcard.img seek=640 conv=notrunc
   dd if=build/hello_world/zephyr/zephyr.stm32 of=sdcard.img seek=1152 conv=notrunc

The :zephyr:code-sample:`usb-mass` sample, flashed over USB as above, presents the card in the
board to the host as a USB disk, so ``sdcard.img`` can be written to it with ``dd``. Then set the
boot switches to SD card boot (SW1 101) and reset the board.
