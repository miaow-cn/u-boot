// SPDX-License-Identifier: GPL-2.0+

#include <dm.h>
#include <init.h>
#include <log.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

int arch_setup_dest_addr(void)
{
	/* Keep the SDRAM map for payloads, but reserve U-Boot's RAM on-chip. */
	if (IS_ENABLED(CONFIG_ARMV7M_XIP))
		gd->relocaddr = CFG_SYS_AXI_SRAM_BASE + CFG_SYS_AXI_SRAM_SIZE;

	return 0;
}

int dram_init(void)
{
	struct udevice *dev;
	int ret;

	ret = uclass_get_device(UCLASS_RAM, 0, &dev);
	if (ret) {
		log_err("DRAM init failed: %d\n", ret);
		return ret;
	}

	ret = fdtdec_setup_mem_size_base();
	if (ret)
		log_err("DRAM size setup failed: %d\n", ret);

	return ret;
}

int dram_init_banksize(void)
{
	return fdtdec_setup_memory_banksize();
}
