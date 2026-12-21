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
	"stdin=usbacm,nulldev\0"                \
	"stdout=usbacm,nulldev\0"               \
	"stderr=usbacm,nulldev\0"               \
	"kernel_addr_r=0xc0008000\0"           \
	"fdtfile=stm32h743-fk743m5-xih6.dtb\0" \
	"fdt_addr_r=0xc1000000\0"              \
	"scriptaddr=0xc1010000\0"              \
	"pxefile_addr_r=0xc1020000\0"          \
	"ramdisk_addr_r=0xc1100000\0"          \
	"spi_addr_r=0xc1800000\0"              \
	"rescueargs=console=ttyGS0 rdinit=/init\0" \
	"bootcmd_sd=" \
		"if mmc dev 0 && mmc rescan; then " \
			"sysboot mmc 0:1 fat ${scriptaddr} /extlinux/extlinux.conf; " \
		"fi\0" \
	"bootcmd_spi=" \
		"if sf probe 0 && sf read ${spi_addr_r} 0 0x400000; then " \
			"if iminfo ${spi_addr_r}; then " \
				"setenv bootargs ${rescueargs}; " \
				"bootm ${spi_addr_r}; " \
			"fi; " \
		"fi\0" \
	"bootcmd_sdram=" \
		"if itest.l *0xc0800024 == 0x016f2818 && " \
		   "itest.l *0xc0c10004 == 0x52444c4e && " \
		   "itest.w *0xc0d00000 == 0x8b1f; then " \
			"setexpr ramdisk_size *0xc0c10000; " \
			"if itest ${ramdisk_size} -gt 0 && " \
			   "itest ${ramdisk_size} -le 0x200000 && " \
			   "fdt addr 0xc0c00000; then " \
				"setenv bootargs ${rescueargs}; " \
				"bootz 0xc0800000 0xc0d00000:${ramdisk_size} 0xc0c00000; " \
			"fi; " \
		"fi\0" BOOTENV

#endif
