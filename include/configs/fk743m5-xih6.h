/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __CONFIG_FK743M5_XIH6_H
#define __CONFIG_FK743M5_XIH6_H

#include <linux/sizes.h>

#define CFG_SYS_BOOTMAPSZ 	SZ_16M
#define CFG_SYS_FLASH_BASE 	0x08000000
#define CFG_SYS_HZ_CLOCK 	1000000
#define CFG_SYS_AXI_SRAM_BASE	0x24000000
#define CFG_SYS_AXI_SRAM_SIZE	SZ_512K

#define BOOT_TARGET_DEVICES(func) func(MMC, mmc, 0)

#include <config_distro_bootcmd.h>

#define CFG_EXTRA_ENV_SETTINGS                 \
	"kernel_addr_r=0xc0008000\0"           \
	"fdtfile=stm32h743-fk743m5-xih6.dtb\0" \
	"fdt_addr_r=0xc1000000\0"              \
	"scriptaddr=0xc1010000\0"              \
	"pxefile_addr_r=0xc1020000\0"          \
	"ramdisk_addr_r=0xc1100000\0" BOOTENV

#endif
