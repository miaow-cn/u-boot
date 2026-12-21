// SPDX-License-Identifier: GPL-2.0+

#include <dm.h>
#include <event.h>
#include <init.h>
#include <iomux.h>
#include <led.h>
#include <log.h>
#include <stdio.h>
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

#if IS_ENABLED(CONFIG_USB_FUNCTION_ACM)
void board_quiesce_devices(void)
{
	int file;

	for (file = 0; file < MAX_FILES; file++) {
		if (iomux_doenv(file, "nulldev"))
			log_err("Failed to release USB console stream %d\n", file);
	}
}
#endif

#if IS_ENABLED(CONFIG_LED_SW_BLINK)
static int status_led_start(void)
{
	struct udevice *dev;
	int ret;

	ret = led_get_by_label("blue:status", &dev);
	if (!ret)
		ret = led_set_period(dev, 500);
	if (!ret)
		ret = led_set_state(dev, LEDST_BLINK);
	if (ret)
		log_err("Status LED init failed: %d\n", ret);

	return ret;
}
EVENT_SPY_SIMPLE(EVT_MAIN_LOOP, status_led_start);
#endif
