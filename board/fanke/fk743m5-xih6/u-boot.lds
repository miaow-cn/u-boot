/* SPDX-License-Identifier: GPL-2.0+ */

#include <config.h>

OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY {
	flash (rx) : ORIGIN = CFG_SYS_FLASH_BASE, LENGTH = SZ_2M
	axi (rw)   : ORIGIN = CFG_SYS_AXI_SRAM_BASE, LENGTH = CFG_SYS_AXI_SRAM_SIZE
}

SECTIONS {
	__image_copy_start = ADDR(.text);
	.text : {
		KEEP(*(.vectors))
		*(.text*)
	} > flash

	.rodata : {
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(.rodata*)))
	} > flash

	.data : ALIGN(8) {
		__xip_data_start = .;
		*(.data* .got*)
		. = ALIGN(4);
		KEEP(*(SORT(__u_boot_list*)))
		. = ALIGN(8);
		__xip_data_end = .;
	} > axi AT> flash
	__xip_data_load = LOADADDR(.data);
	__image_copy_end = LOADADDR(.data) + SIZEOF(.data);
	_image_binary_end = __image_copy_end;
	_end = _image_binary_end;

	.bss (NOLOAD) : {
		__bss_start = .;
		*(.bss*)
		. = ALIGN(8);
		__bss_end = .;
	} > axi

	/DISCARD/ : { *(.ARM.exidx* .ARM.extab*) }
}

ASSERT(CONFIG_CUSTOM_SYS_INIT_SP_ADDR >= __bss_end + SZ_64K,
       "Insufficient AXI SRAM below the initial stack pointer")
ASSERT(ORIGIN(axi) + LENGTH(axi) >=
       CONFIG_CUSTOM_SYS_INIT_SP_ADDR + CONFIG_SYS_MALLOC_LEN + SZ_64K,
       "Insufficient AXI SRAM for runtime reservations")
