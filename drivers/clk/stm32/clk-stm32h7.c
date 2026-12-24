// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2017, STMicroelectronics - All Rights Reserved
 * Author(s): Patrice Chotard, <patrice.chotard@foss.st.com> for STMicroelectronics.
 */

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <dm.h>
#include <log.h>
#include <regmap.h>
#include <stdio.h>
#include <syscon.h>
#include <asm/io.h>
#include <dm/device_compat.h>
#include <dm/root.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/math64.h>

#include <dt-bindings/clock/stm32h7-clks.h>

/* must be equal to last peripheral clock index */
#define LAST_PERIF_BANK SYSCFG_CK
#define KERN_CLK_ID(id)	((id) - KERN_BANK + LAST_PERIF_BANK - PERIF_BANK + 1)

/* RCC CR specific definitions */
#define RCC_CR_HSION			BIT(0)
#define RCC_CR_HSIRDY			BIT(2)
#define RCC_CR_CSION			BIT(7)
#define RCC_CR_CSIRDY			BIT(8)
#define RCC_CR_HSI48ON			BIT(12)
#define RCC_CR_HSI48RDY			BIT(13)

#define RCC_CR_HSEON			BIT(16)
#define RCC_CR_HSERDY			BIT(17)
#define RCC_CR_HSEBYP			BIT(18)
#define RCC_CR_PLL1ON			BIT(24)
#define RCC_CR_PLL1RDY			BIT(25)
#define RCC_CR_PLL2ON			BIT(26)
#define RCC_CR_PLL2RDY			BIT(27)
#define RCC_CR_PLL3ON			BIT(28)
#define RCC_CR_PLL3RDY			BIT(29)

#define RCC_CR_HSIDIV_MASK		GENMASK(4, 3)
#define RCC_CR_HSIDIV_SHIFT		3

#define STM32_HSI_RATE			64000000
#define STM32_CSI_RATE			4000000

#define RCC_CFGR_SW_MASK		GENMASK(2, 0)
#define RCC_CFGR_SW_HSI			0
#define RCC_CFGR_SW_CSI			1
#define RCC_CFGR_SW_HSE			2
#define RCC_CFGR_SW_PLL1		3
#define RCC_CFGR_SWS_MASK		GENMASK(5, 3)
#define RCC_CFGR_SWS_SHIFT		3
#define RCC_CFGR_TIMPRE			BIT(15)

#define RCC_PLLCKSELR_PLLSRC_HSI	0
#define RCC_PLLCKSELR_PLLSRC_CSI	1
#define RCC_PLLCKSELR_PLLSRC_HSE	2
#define RCC_PLLCKSELR_PLLSRC_NO_CLK	3

#define RCC_PLLCKSELR_PLLSRC_MASK	GENMASK(1, 0)

#define RCC_PLLCKSELR_DIVM1_SHIFT	4
#define RCC_PLLCKSELR_DIVM1_MASK	GENMASK(9, 4)
#define RCC_PLLCKSELR_DIVM2_SHIFT	12
#define RCC_PLLCKSELR_DIVM3_SHIFT	20
#define RCC_PLLDIVR_DIVN_MASK		GENMASK(8, 0)
#define RCC_PLLDIVR_DIVOUT_MASK		GENMASK(6, 0)
#define RCC_PLLDIVR_DIVP_SHIFT		9
#define RCC_PLLDIVR_DIVQ_SHIFT		16
#define RCC_PLLDIVR_DIVR_SHIFT		24

#define RCC_PLLFRACR_FRACN_MASK		GENMASK(15, 3)
#define PLL_FRAC_DIV			8192

#define RCC_PLLCFGR_PLL1RGE_SHIFT	2
#define		PLL1RGE_1_2_MHZ		0
#define		PLL1RGE_2_4_MHZ		1
#define		PLL1RGE_4_8_MHZ		2
#define		PLL1RGE_8_16_MHZ	3
#define RCC_PLLCFGR_DIVP1EN		BIT(16)
#define RCC_PLLCFGR_DIVQ1EN		BIT(17)
#define RCC_PLLCFGR_DIVR1EN		BIT(18)
#define RCC_PLLCFGR_PLL2RGE_SHIFT	6
#define RCC_PLLCFGR_DIVR2EN		BIT(21)
#define RCC_PLLCFGR_PLL3VCOSEL		BIT(9)
#define RCC_PLLCFGR_DIVR3EN		BIT(24)

#define RCC_D1CFGR_HPRE_MASK		GENMASK(3, 0)

#define RCC_D1CFGR_HPRE_DIV2		8

#define RCC_D1CFGR_D1PPRE_MASK		GENMASK(6, 4)
#define RCC_D1CFGR_D1PPRE_DIVIDED	BIT(6)

#define RCC_D1CFGR_D1CPRE_MASK		GENMASK(11, 8)

#define RCC_D2CFGR_D2PPRE1_MASK		GENMASK(6, 4)
#define RCC_D2CFGR_D2PPRE1_DIVIDED	BIT(6)

#define RCC_D2CFGR_D2PPRE2_MASK		GENMASK(10, 8)
#define RCC_D2CFGR_D2PPRE2_DIVIDED	BIT(10)

#define RCC_D3CFGR_D3PPRE_MASK		GENMASK(6, 4)
#define RCC_D3CFGR_D3PPRE_DIVIDED	BIT(6)

#define RCC_D1CCIPR_FMCSRC_MASK		GENMASK(1, 0)
#define		FMCSRC_HCLKD1		0
#define		FMCSRC_PLL1_Q_CK	1
#define		FMCSRC_PLL2_R_CK	2
#define		FMCSRC_PER_CK		3

#define RCC_D1CCIPR_QSPISRC_MASK	GENMASK(5, 4)
#define RCC_D1CCIPR_QSPISRC_SHIFT	4
#define		QSPISRC_HCLKD1		0
#define		QSPISRC_PLL1_Q_CK	1
#define		QSPISRC_PLL2_R_CK	2
#define		QSPISRC_PER_CK		3

#define RCC_D1CCIPR_SDMMCSEL		BIT(16)
#define RCC_D1CCIPR_CKPERSEL_MASK	GENMASK(29, 28)

#define RCC_D2CCIP2R_USART16SEL_MASK	GENMASK(5, 3)
#define RCC_D2CCIP2R_USBSEL_MASK	GENMASK(21, 20)
#define RCC_D2CCIP2R_USBSEL_HSI48	3
#define RCC_AHB1LPENR_USB2OTGHSULPILPEN	BIT(28)
#define RCC_BDCR_LSERDY			BIT(1)
#define RCC_CSR_LSIRDY			BIT(1)

#define RCC_APB4ENR_SYSCFGEN		BIT(1)

#define STM32_DBGMCU_IDC			0x5c001000
#define STM32_DBGMCU_REV_ID_MASK		GENMASK(31, 16)
#define STM32_DBGMCU_REV_V		0x2003
#define STM32_SYSCFG_BASE		0x58000400
#define SYSCFG_CCCSR			0x20
#define SYSCFG_CCCSR_EN			BIT(0)
#define SYSCFG_CCCSR_READY		BIT(8)
#define SYSCFG_PWRCR			0x2c
#define SYSCFG_PWRCR_ODEN		BIT(0)
#define STM32_FLASH_ACR			0x52002000
#define FLASH_ACR_LATENCY_MASK		GENMASK(3, 0)
#define FLASH_ACR_WRHIGHFREQ_MASK		GENMASK(5, 4)
#define FLASH_ACR_240MHZ			(4 | (2 << 4))

#define PWR_CR3				0x0c
#define PWR_CR3_BYPASS			BIT(0)
#define PWR_CR3_LDOEN			BIT(1)
#define PWR_CR3_SCUEN			BIT(2)
#define PWR_D3CR			0x18
#define PWR_D3CR_VOS_MASK		GENMASK(15, 14)
#define PWR_D3CR_VOS_SHIFT		14
#define		VOS_SCALE_3		1
#define		VOS_SCALE_2		2
#define		VOS_SCALE_1		3
#define PWR_D3CR_VOSREADY		BIT(13)

enum stm32_pll {
	PLL1,
	PLL2,
	PLL3,
	PLL_COUNT,
};

enum pll_output {
	PLL_P,
	PLL_Q,
	PLL_R,
};

struct stm32_rcc_regs {
	u32 cr;		/* 0x00 Source Control Register */
	u32 icscr;	/* 0x04 Internal Clock Source Calibration Register */
	u32 crrcr;	/* 0x08 Clock Recovery RC Register */
	u32 reserved1;	/* 0x0c reserved */
	u32 cfgr;	/* 0x10 Clock Configuration Register */
	u32 reserved2;	/* 0x14 reserved */
	u32 d1cfgr;	/* 0x18 Domain 1 Clock Configuration Register */
	u32 d2cfgr;	/* 0x1c Domain 2 Clock Configuration Register */
	u32 d3cfgr;	/* 0x20 Domain 3 Clock Configuration Register */
	u32 reserved3;	/* 0x24 reserved */
	u32 pllckselr;	/* 0x28 PLLs Clock Source Selection Register */
	u32 pllcfgr;	/* 0x2c PLLs Configuration Register */
	struct {
		u32 divr;
		u32 fracr;
	} pll[PLL_COUNT]; /* 0x30-0x44 PLL divider and fractional registers */
	u32 reserved4;	/* 0x48 reserved */
	u32 d1ccipr;	/* 0x4c Domain 1 Kernel Clock Configuration Register */
	u32 d2ccip1r;	/* 0x50 Domain 2 Kernel Clock Configuration Register */
	u32 d2ccip2r;	/* 0x54 Domain 2 Kernel Clock Configuration Register */
	u32 d3ccipr;	/* 0x58 Domain 3 Kernel Clock Configuration Register */
	u32 reserved5;	/* 0x5c reserved */
	u32 cier;	/* 0x60 Clock Source Interrupt Enable Register */
	u32 cifr;	/* 0x64 Clock Source Interrupt Flag Register */
	u32 cicr;	/* 0x68 Clock Source Interrupt Clear Register */
	u32 reserved6;	/* 0x6c reserved */
	u32 bdcr;	/* 0x70 Backup Domain Control Register */
	u32 csr;	/* 0x74 Clock Control and Status Register */
	u32 reserved7;	/* 0x78 reserved */

	u32 ahb3rstr;	/* 0x7c AHB3 Peripheral Reset Register */
	u32 ahb1rstr;	/* 0x80 AHB1 Peripheral Reset Register */
	u32 ahb2rstr;	/* 0x84 AHB2 Peripheral Reset Register */
	u32 ahb4rstr;	/* 0x88 AHB4 Peripheral Reset Register */

	u32 apb3rstr;	/* 0x8c APB3 Peripheral Reset Register */
	u32 apb1lrstr;	/* 0x90 APB1 low Peripheral Reset Register */
	u32 apb1hrstr;	/* 0x94 APB1 high Peripheral Reset Register */
	u32 apb2rstr;	/* 0x98 APB2 Clock Register */
	u32 apb4rstr;	/* 0x9c APB4 Clock Register */

	u32 gcr;	/* 0xa0 Global Control Register */
	u32 reserved8;	/* 0xa4 reserved */
	u32 d3amr;	/* 0xa8 D3 Autonomous mode Register */
	u32 reserved9[9];/* 0xac to 0xcc reserved */
	u32 rsr;	/* 0xd0 Reset Status Register */
	u32 ahb3enr;	/* 0xd4 AHB3 Clock Register */
	u32 ahb1enr;	/* 0xd8 AHB1 Clock Register */
	u32 ahb2enr;	/* 0xdc AHB2 Clock Register */
	u32 ahb4enr;	/* 0xe0 AHB4 Clock Register */

	u32 apb3enr;	/* 0xe4 APB3 Clock Register */
	u32 apb1lenr;	/* 0xe8 APB1 low Clock Register */
	u32 apb1henr;	/* 0xec APB1 high Clock Register */
	u32 apb2enr;	/* 0xf0 APB2 Clock Register */
	u32 apb4enr;	/* 0xf4 APB4 Clock Register */
	u32 reserved10[2];
	u32 ahb1lpenr;	/* 0x100 AHB1 Sleep Clock Register */
};

#define RCC_AHB3ENR	offsetof(struct stm32_rcc_regs, ahb3enr)
#define RCC_AHB1ENR	offsetof(struct stm32_rcc_regs, ahb1enr)
#define RCC_AHB2ENR	offsetof(struct stm32_rcc_regs, ahb2enr)
#define RCC_AHB4ENR	offsetof(struct stm32_rcc_regs, ahb4enr)
#define RCC_APB3ENR	offsetof(struct stm32_rcc_regs, apb3enr)
#define RCC_APB1LENR	offsetof(struct stm32_rcc_regs, apb1lenr)
#define RCC_APB1HENR	offsetof(struct stm32_rcc_regs, apb1henr)
#define RCC_APB2ENR	offsetof(struct stm32_rcc_regs, apb2enr)
#define RCC_APB4ENR	offsetof(struct stm32_rcc_regs, apb4enr)

struct clk_cfg {
	u32 gate_offset;
	u8  gate_bit_idx;
	const char *name;
};

/*
 * the way all these entries are sorted in this array could seem
 * unlogical, but we are dependant of kernel DT_bindings,
 * where clocks are separate in 2 banks, peripheral clocks and
 * kernel clocks.
 */

static const struct clk_cfg clk_map[] = {
	{RCC_AHB3ENR,  31, "d1sram1"},	/* peripheral clocks */
	{RCC_AHB3ENR,  30, "itcm"},
	{RCC_AHB3ENR,  29, "dtcm2"},
	{RCC_AHB3ENR,  28, "dtcm1"},
	{RCC_AHB3ENR,   8, "flitf"},
	{RCC_AHB3ENR,   5, "jpgdec"},
	{RCC_AHB3ENR,   4, "dma2d"},
	{RCC_AHB3ENR,   0, "mdma"},
	{RCC_AHB1ENR,  28, "usb2ulpi"},
	{RCC_AHB1ENR,  17, "eth1rx"},
	{RCC_AHB1ENR,  16, "eth1tx"},
	{RCC_AHB1ENR,  15, "eth1mac"},
	{RCC_AHB1ENR,  14, "art"},
	{RCC_AHB1ENR,  26, "usb1ulpi"},
	{RCC_AHB1ENR,   1, "dma2"},
	{RCC_AHB1ENR,   0, "dma1"},
	{RCC_AHB2ENR,  31, "d2sram3"},
	{RCC_AHB2ENR,  30, "d2sram2"},
	{RCC_AHB2ENR,  29, "d2sram1"},
	{RCC_AHB2ENR,   5, "hash"},
	{RCC_AHB2ENR,   4, "crypt"},
	{RCC_AHB2ENR,   0, "camitf"},
	{RCC_AHB4ENR,  28, "bkpram"},
	{RCC_AHB4ENR,  25, "hsem"},
	{RCC_AHB4ENR,  21, "bdma"},
	{RCC_AHB4ENR,  19, "crc"},
	{RCC_AHB4ENR,  10, "gpiok"},
	{RCC_AHB4ENR,   9, "gpioj"},
	{RCC_AHB4ENR,   8, "gpioi"},
	{RCC_AHB4ENR,   7, "gpioh"},
	{RCC_AHB4ENR,   6, "gpiog"},
	{RCC_AHB4ENR,   5, "gpiof"},
	{RCC_AHB4ENR,   4, "gpioe"},
	{RCC_AHB4ENR,   3, "gpiod"},
	{RCC_AHB4ENR,   2, "gpioc"},
	{RCC_AHB4ENR,   1, "gpiob"},
	{RCC_AHB4ENR,   0, "gpioa"},
	{RCC_APB3ENR,   6, "wwdg1"},
	{RCC_APB1LENR, 29, "dac12"},
	{RCC_APB1LENR, 11, "wwdg2"},
	{RCC_APB1LENR,  8, "tim14"},
	{RCC_APB1LENR,  7, "tim13"},
	{RCC_APB1LENR,  6, "tim12"},
	{RCC_APB1LENR,  5, "tim7"},
	{RCC_APB1LENR,  4, "tim6"},
	{RCC_APB1LENR,  3, "tim5"},
	{RCC_APB1LENR,  2, "tim4"},
	{RCC_APB1LENR,  1, "tim3"},
	{RCC_APB1LENR,  0, "tim2"},
	{RCC_APB1HENR,  5, "mdios"},
	{RCC_APB1HENR,  4, "opamp"},
	{RCC_APB1HENR,  1, "crs"},
	{RCC_APB2ENR,  18, "tim17"},
	{RCC_APB2ENR,  17, "tim16"},
	{RCC_APB2ENR,  16, "tim15"},
	{RCC_APB2ENR,   1, "tim8"},
	{RCC_APB2ENR,   0, "tim1"},
	{RCC_APB4ENR,  26, "tmpsens"},
	{RCC_APB4ENR,  16, "rtcapb"},
	{RCC_APB4ENR,  15, "vref"},
	{RCC_APB4ENR,  14, "comp12"},
	{RCC_APB4ENR,   1, "syscfg"},
	{RCC_AHB3ENR,  16, "sdmmc1"},	/* kernel clocks */
	{RCC_AHB3ENR,  14, "quadspi"},
	{RCC_AHB3ENR,  12, "fmc"},
	{RCC_AHB1ENR,  27, "usb2otg"},
	{RCC_AHB1ENR,  25, "usb1otg"},
	{RCC_AHB1ENR,   5, "adc12"},
	{RCC_AHB2ENR,   9, "sdmmc2"},
	{RCC_AHB2ENR,   6, "rng"},
	{RCC_AHB4ENR,  24, "adc3"},
	{RCC_APB3ENR,   4, "dsi"},
	{RCC_APB3ENR,   3, "ltdc"},
	{RCC_APB1LENR, 31, "usart8"},
	{RCC_APB1LENR, 30, "usart7"},
	{RCC_APB1LENR, 27, "hdmicec"},
	{RCC_APB1LENR, 23, "i2c3"},
	{RCC_APB1LENR, 22, "i2c2"},
	{RCC_APB1LENR, 21, "i2c1"},
	{RCC_APB1LENR, 20, "uart5"},
	{RCC_APB1LENR, 19, "uart4"},
	{RCC_APB1LENR, 18, "usart3"},
	{RCC_APB1LENR, 17, "usart2"},
	{RCC_APB1LENR, 16, "spdifrx"},
	{RCC_APB1LENR, 15, "spi3"},
	{RCC_APB1LENR, 14, "spi2"},
	{RCC_APB1LENR,  9, "lptim1"},
	{RCC_APB1HENR,  8, "fdcan"},
	{RCC_APB1HENR,  2, "swp"},
	{RCC_APB2ENR,  29, "hrtim"},
	{RCC_APB2ENR,  28, "dfsdm1"},
	{RCC_APB2ENR,  24, "sai3"},
	{RCC_APB2ENR,  23, "sai2"},
	{RCC_APB2ENR,  22, "sai1"},
	{RCC_APB2ENR,  20, "spi5"},
	{RCC_APB2ENR,  13, "spi4"},
	{RCC_APB2ENR,  12, "spi1"},
	{RCC_APB2ENR,   5, "usart6"},
	{RCC_APB2ENR,   4, "usart1"},
	{RCC_APB4ENR,  21, "sai4a"},
	{RCC_APB4ENR,  21, "sai4b"},
	{RCC_APB4ENR,  12, "lptim5"},
	{RCC_APB4ENR,  11, "lptim4"},
	{RCC_APB4ENR,  10, "lptim3"},
	{RCC_APB4ENR,   9, "lptim2"},
	{RCC_APB4ENR,   7, "i2c4"},
	{RCC_APB4ENR,   5,  "spi6"},
	{RCC_APB4ENR,   3, "lpuart1"},
};

struct stm32_clk {
	struct stm32_rcc_regs *rcc_base;
	struct regmap *pwr_regmap;
};

struct pll_psc {
	u8	divm;
	u16	divn;
	u8	divp;
	u8	divq;
	u8	divr;
};

static const struct pll_psc sys_pll_psc = {
#if IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6)
	/* HSE = 25 MHz, VCO = 960 MHz, CPU = 480 MHz. */
	.divm = 5,
	.divn = 192,
	.divp = 2,
	.divq = 4,
	.divr = 2,
#else
	/* HSE = 25 MHz, VCO = 500 MHz, CPU = 250 MHz. */
	.divm = 4,
	.divn = 80,
	.divp = 2,
	.divq = 2,
	.divr = 2,
#endif
};

enum apb {
	APB1,
	APB2,
	APB3,
	APB4,
};

static int stm32_clk_wait(struct udevice *dev, void __iomem *addr,
			  u32 mask, u32 value)
{
	unsigned int count = 1000000;

	/* The timer itself needs this clock provider, so do not use timed polls. */
	while (count--) {
		if ((readl(addr) & mask) == value)
			return 0;
	}

	dev_err(dev, "clock setup timeout at %p (mask %#x, expected %#x)\n",
		addr, mask, value);
	return -ETIMEDOUT;
}

static int stm32h7_enable_vos0(struct udevice *dev, void __iomem *pwr_base)
{
	struct stm32_clk *priv = dev_get_priv(dev);
	void __iomem *syscfg = (void __iomem *)STM32_SYSCFG_BASE;
	void __iomem *flash = (void __iomem *)STM32_FLASH_ACR;
	u32 supply = readl(pwr_base + PWR_CR3);
	int ret;

	if (FIELD_GET(STM32_DBGMCU_REV_ID_MASK,
		      readl(STM32_DBGMCU_IDC)) != STM32_DBGMCU_REV_V) {
		dev_err(dev, "480 MHz requires STM32H743 revision V\n");
		return -ENODEV;
	}
	if (!(supply & PWR_CR3_LDOEN) || (supply & PWR_CR3_BYPASS)) {
		dev_err(dev, "VOS0 requires the internal LDO\n");
		return -EINVAL;
	}

	setbits_le32(&priv->rcc_base->apb4enr, RCC_APB4ENR_SYSCFGEN);
	readl(&priv->rcc_base->apb4enr);
	setbits_le32(syscfg + SYSCFG_PWRCR, SYSCFG_PWRCR_ODEN);
	readl(syscfg + SYSCFG_PWRCR);
	ret = stm32_clk_wait(dev, pwr_base + PWR_D3CR,
			     PWR_D3CR_VOSREADY, PWR_D3CR_VOSREADY);
	if (ret)
		return ret;

	/* RM0433 Table 17: VOS0, AXI = 240 MHz, 4 WS, WRHIGHFREQ = 2. */
	clrsetbits_le32(flash, FLASH_ACR_LATENCY_MASK | FLASH_ACR_WRHIGHFREQ_MASK,
		       FLASH_ACR_240MHZ);
	return stm32_clk_wait(dev, flash,
			      FLASH_ACR_LATENCY_MASK | FLASH_ACR_WRHIGHFREQ_MASK,
			      FLASH_ACR_240MHZ);
}

static int configure_clocks(struct udevice *dev)
{
	struct stm32_clk *priv = dev_get_priv(dev);
	struct stm32_rcc_regs *regs = priv->rcc_base;
	uint8_t *pwr_base = (uint8_t *)regmap_get_range(priv->pwr_regmap, 0);
	uint32_t pllckselr = 0;
	uint32_t pll1divr = 0;
	uint32_t pllcfgr = 0;
	u32 pll_on = RCC_CR_PLL1ON, pll_ready = RCC_CR_PLL1RDY;
	int ret;

	/* Switch on HSI */
	setbits_le32(&regs->cr, RCC_CR_HSION);
	ret = stm32_clk_wait(dev, &regs->cr, RCC_CR_HSIRDY, RCC_CR_HSIRDY);
	if (ret)
		return ret;

	/* Reset CFGR, now HSI is the default system clock */
	writel(0, &regs->cfgr);
	ret = stm32_clk_wait(dev, &regs->cfgr, RCC_CFGR_SWS_MASK, 0);
	if (ret)
		return ret;

	/* Set all kernel domain clock registers to reset value*/
	writel(0x0, &regs->d1ccipr);
	writel(0x0, &regs->d2ccip1r);
	writel(0x0, &regs->d2ccip2r);

	/* Set voltage scaling at scale 1 (1,15 - 1,26 Volts) */
	clrsetbits_le32(pwr_base + PWR_D3CR, PWR_D3CR_VOS_MASK,
			VOS_SCALE_1 << PWR_D3CR_VOS_SHIFT);
	/* Lock supply configuration update */
#if IS_ENABLED(CONFIG_TARGET_STM32H747_DISCO)
	clrbits_le32(pwr_base + PWR_CR3, PWR_CR3_LDOEN);
#else
	clrbits_le32(pwr_base + PWR_CR3, PWR_CR3_SCUEN);
#endif
	ret = stm32_clk_wait(dev, pwr_base + PWR_D3CR,
			     PWR_D3CR_VOSREADY, PWR_D3CR_VOSREADY);
	if (ret)
		return ret;

	if (IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6)) {
		ret = stm32h7_enable_vos0(dev, pwr_base);
		if (ret)
			return ret;
		pll_on |= RCC_CR_PLL2ON | RCC_CR_PLL3ON;
		pll_ready |= RCC_CR_PLL2RDY | RCC_CR_PLL3RDY;
	}

	/* Stop PLLs after the system has switched to HSI. */
	clrbits_le32(&regs->cr, pll_on);
	ret = stm32_clk_wait(dev, &regs->cr, pll_ready, 0);
	if (ret)
		return ret;

	/* disable HSE to configure it  */
	clrbits_le32(&regs->cr, RCC_CR_HSEON);
	ret = stm32_clk_wait(dev, &regs->cr, RCC_CR_HSERDY, 0);
	if (ret)
		return ret;

	/* clear HSE bypass and set it ON */
	clrbits_le32(&regs->cr, RCC_CR_HSEBYP);
	/* Switch on HSE */
	setbits_le32(&regs->cr, RCC_CR_HSEON);
	ret = stm32_clk_wait(dev, &regs->cr, RCC_CR_HSERDY, RCC_CR_HSERDY);
	if (ret)
		return ret;

	/* Select HSE as PLL clock source */
	pllckselr |= RCC_PLLCKSELR_PLLSRC_HSE;
	pllckselr |= sys_pll_psc.divm << RCC_PLLCKSELR_DIVM1_SHIFT;
	if (IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6))
		pllckselr |= (5 << RCC_PLLCKSELR_DIVM2_SHIFT) |
			     (25 << RCC_PLLCKSELR_DIVM3_SHIFT);
	writel(pllckselr, &regs->pllckselr);

	pll1divr |= (sys_pll_psc.divr - 1) << RCC_PLLDIVR_DIVR_SHIFT;
	pll1divr |= (sys_pll_psc.divq - 1) << RCC_PLLDIVR_DIVQ_SHIFT;
	pll1divr |= (sys_pll_psc.divp - 1) << RCC_PLLDIVR_DIVP_SHIFT;
	pll1divr |= (sys_pll_psc.divn - 1);
	writel(pll1divr, &regs->pll[PLL1].divr);

	pllcfgr |= PLL1RGE_4_8_MHZ << RCC_PLLCFGR_PLL1RGE_SHIFT;
	pllcfgr |= RCC_PLLCFGR_DIVP1EN;
	pllcfgr |= RCC_PLLCFGR_DIVQ1EN;
	pllcfgr |= RCC_PLLCFGR_DIVR1EN;
	if (IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6)) {
		/* PLL2: 25 / 5 * 160 / 4 = 200 MHz for FMC and SDMMC. */
		writel((4 - 1) << RCC_PLLDIVR_DIVR_SHIFT |
		       (2 - 1) << RCC_PLLDIVR_DIVQ_SHIFT |
		       (2 - 1) << RCC_PLLDIVR_DIVP_SHIFT | (160 - 1),
		       &regs->pll[PLL2].divr);
		pllcfgr |= PLL1RGE_4_8_MHZ << RCC_PLLCFGR_PLL2RGE_SHIFT;
		pllcfgr |= RCC_PLLCFGR_DIVR2EN;

		/* PLL3: 25 / 25 * 330 / 10 = 33 MHz for LTDC. */
		writel((10 - 1) << RCC_PLLDIVR_DIVR_SHIFT | (330 - 1),
		       &regs->pll[PLL3].divr);
		pllcfgr |= RCC_PLLCFGR_PLL3VCOSEL | RCC_PLLCFGR_DIVR3EN;
	}
	writel(pllcfgr, &regs->pllcfgr);

	/* pll setup, enable it */
	setbits_le32(&regs->cr, pll_on);
	ret = stm32_clk_wait(dev, &regs->cr, pll_ready, pll_ready);
	if (ret)
		return ret;

	/* HCLK = CPU / 2. */
	clrsetbits_le32(&regs->d1cfgr, RCC_D1CFGR_HPRE_MASK,
			RCC_D1CFGR_HPRE_DIV2);

	if (IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6)) {
		/* CPU / 1, AHB / 2, all APB domains / 2: 480/240/120 MHz. */
		writel(RCC_D1CFGR_HPRE_DIV2 | RCC_D1CFGR_D1PPRE_DIVIDED,
		       &regs->d1cfgr);
		writel(RCC_D2CFGR_D2PPRE1_DIVIDED | RCC_D2CFGR_D2PPRE2_DIVIDED,
		       &regs->d2cfgr);
		writel(RCC_D3CFGR_D3PPRE_DIVIDED, &regs->d3cfgr);
	}

	/*  select PLL1 as system clock source (sys_ck)*/
	clrsetbits_le32(&regs->cfgr, RCC_CFGR_SW_MASK, RCC_CFGR_SW_PLL1);
	ret = stm32_clk_wait(dev, &regs->cfgr, RCC_CFGR_SWS_MASK,
			     RCC_CFGR_SW_PLL1 << RCC_CFGR_SWS_SHIFT);
	if (ret)
		return ret;

	if (IS_ENABLED(CONFIG_TARGET_FK743M5_XIH6)) {
		void __iomem *cccsr = (void __iomem *)(STM32_SYSCFG_BASE + SYSCFG_CCCSR);

		writel(FMCSRC_PLL2_R_CK | RCC_D1CCIPR_SDMMCSEL, &regs->d1ccipr);
		setbits_le32(&regs->cr, RCC_CR_CSION);
		ret = stm32_clk_wait(dev, &regs->cr, RCC_CR_CSIRDY, RCC_CR_CSIRDY);
		if (ret)
			return ret;
		writel(SYSCFG_CCCSR_EN, cccsr);
		return stm32_clk_wait(dev, cccsr, SYSCFG_CCCSR_READY,
				      SYSCFG_CCCSR_READY);
	}

	/* sdram: use pll1_q as fmc_k clk */
	clrsetbits_le32(&regs->d1ccipr, RCC_D1CCIPR_FMCSRC_MASK,
			FMCSRC_PLL1_Q_CK);

	return 0;
}

static u32 stm32_get_HSI_divider(struct stm32_rcc_regs *regs)
{
	u32 divider;

	/* get HSI divider value */
	divider = readl(&regs->cr) & RCC_CR_HSIDIV_MASK;
	divider = divider >> RCC_CR_HSIDIV_SHIFT;

	return divider;
};

enum pllsrc {
	HSE,
	LSE,
	HSI,
	CSI,
	I2S,
	TIMER,
	PLLSRC_NB,
};

static const char * const pllsrc_name[PLLSRC_NB] = {
	[HSE] = "clk-hse",
	[LSE] = "clk-lse",
	[I2S] = "clk-i2s",
	[TIMER] = "timer-clk"
};

static ulong stm32_get_rate(struct stm32_rcc_regs *regs, enum pllsrc pllsrc)
{
	struct clk clk;
	struct udevice *fixed_clock_dev = NULL;
	int ret;
	const char *name = pllsrc_name[pllsrc];

	if (pllsrc == HSI)
		return STM32_HSI_RATE >> stm32_get_HSI_divider(regs);
	if (pllsrc == CSI)
		return STM32_CSI_RATE;

	log_debug("pllsrc name %s\n", name);

	clk.id = 0;
	ret = uclass_get_device_by_name(UCLASS_CLK, name, &fixed_clock_dev);
	if (ret) {
		log_err("Can't find clk %s (%d)", name, ret);
		return ret;
	}

	ret = clk_request(fixed_clock_dev, &clk);
	if (ret) {
		log_err("Can't request %s clk (%d)", name, ret);
		return ret;
	}

	return clk_get_rate(&clk);
};

static ulong stm32_get_pllsrc_rate(struct stm32_rcc_regs *regs, u32 pllckselr)
{
	switch (pllckselr & RCC_PLLCKSELR_PLLSRC_MASK) {
	case RCC_PLLCKSELR_PLLSRC_HSI:
		return stm32_get_rate(regs, HSI);
	case RCC_PLLCKSELR_PLLSRC_CSI:
		return stm32_get_rate(regs, CSI);
	case RCC_PLLCKSELR_PLLSRC_HSE:
		return stm32_get_rate(regs, HSE);
	default:
		log_err("no PLL input clock selected\n");
		return -ENODEV;
	}
}

static bool stm32_pll_output_enabled(u32 pllcfgr, enum stm32_pll pll,
				     enum pll_output output)
{
	return pllcfgr & (RCC_PLLCFGR_DIVP1EN << (3 * pll + output));
}

static ulong stm32_get_PLL_rate(struct stm32_rcc_regs *regs, enum stm32_pll pll,
			       enum pll_output output)
{
	static const u8 out_shift[] = {
		[PLL_P] = RCC_PLLDIVR_DIVP_SHIFT,
		[PLL_Q] = RCC_PLLDIVR_DIVQ_SHIFT,
		[PLL_R] = RCC_PLLDIVR_DIVR_SHIFT,
	};
	u32 pllckselr = readl(&regs->pllckselr);
	u32 pllcfgr = readl(&regs->pllcfgr);
	u32 divr, divm, divn, divout, fracn = 0;
	ulong pllsrc;

	if (pll >= PLL_COUNT || output >= ARRAY_SIZE(out_shift)) {
		log_err("invalid PLL or output index\n");
		return -EINVAL;
	}
	/* RDY bits are spaced by two, with three output gates per PLL. */
	if (!(readl(&regs->cr) & (RCC_CR_PLL1RDY << (2 * pll))) ||
	    !stm32_pll_output_enabled(pllcfgr, pll, output)) {
		log_err("PLL%u_%c is not available\n", pll + 1, "PQR"[output]);
		return -ENODEV;
	}

	divm = FIELD_GET(RCC_PLLCKSELR_DIVM1_MASK, pllckselr >> (8 * pll));
	pllsrc = stm32_get_pllsrc_rate(regs, pllckselr);
	if (IS_ERR_VALUE(pllsrc))
		return pllsrc;
	if (!pllsrc || !divm) {
		log_err("PLL%u has a zero input rate or divider\n", pll + 1);
		return -EINVAL;
	}

	divr = readl(&regs->pll[pll].divr);
	divn = FIELD_GET(RCC_PLLDIVR_DIVN_MASK, divr) + 1;
	divout = ((divr >> out_shift[output]) & RCC_PLLDIVR_DIVOUT_MASK) + 1;
	if (pllcfgr & BIT(4 * pll))
		fracn = FIELD_GET(RCC_PLLFRACR_FRACN_MASK, readl(&regs->pll[pll].fracr));

	return div_u64((u64)pllsrc * (divn * PLL_FRAC_DIV + fracn),
		       divm * divout * PLL_FRAC_DIV);
}

static ulong stm32_get_sdmmc_rate(struct stm32_rcc_regs *regs)
{
	if (readl(&regs->d1ccipr) & RCC_D1CCIPR_SDMMCSEL)
		return stm32_get_PLL_rate(regs, PLL2, PLL_R);

	return stm32_get_PLL_rate(regs, PLL1, PLL_Q);
}

static ulong stm32_get_per_rate(struct stm32_rcc_regs *regs, u32 source)
{
	switch (source) {
	case 0:
		return stm32_get_rate(regs, HSI);
	case 1:
		return stm32_get_rate(regs, CSI);
	case 2:
		return stm32_get_rate(regs, HSE);
	default:
		log_err("PER_CK is disabled\n");
		return -ENODEV;
	}
}

static ulong stm32_get_memory_rate(struct stm32_rcc_regs *regs, u32 source,
				   ulong hclk)
{
	switch (source) {
	case FMCSRC_HCLKD1:
		return hclk;
	case FMCSRC_PLL1_Q_CK:
		return stm32_get_PLL_rate(regs, PLL1, PLL_Q);
	case FMCSRC_PLL2_R_CK:
		return stm32_get_PLL_rate(regs, PLL2, PLL_R);
	case FMCSRC_PER_CK:
		return stm32_get_per_rate(regs,
			FIELD_GET(RCC_D1CCIPR_CKPERSEL_MASK, readl(&regs->d1ccipr)));
	}

	log_err("invalid FMC/QSPI clock source\n");
	return -EINVAL;
}

static ulong stm32_get_usart16_rate(struct stm32_rcc_regs *regs, u32 source,
				    ulong pclk2)
{
	switch (source) {
	case 0:
		return pclk2;
	case 1:
		return stm32_get_PLL_rate(regs, PLL2, PLL_Q);
	case 2:
		return stm32_get_PLL_rate(regs, PLL3, PLL_Q);
	case 3:
		return stm32_get_rate(regs, HSI);
	case 4:
		return stm32_get_rate(regs, CSI);
	case 5:
		if (!(readl(&regs->bdcr) & RCC_BDCR_LSERDY)) {
			log_err("LSE is not ready\n");
			return -ENODEV;
		}
		return stm32_get_rate(regs, LSE);
	default:
		log_err("USART1/6 kernel clock is disabled\n");
		return -ENODEV;
	}
}

static u32 stm32_get_apb_psc(struct stm32_rcc_regs *regs, enum apb apb)
{
	u32 divider;

	switch (apb) {
	case APB1:
		divider = FIELD_GET(RCC_D2CFGR_D2PPRE1_MASK, readl(&regs->d2cfgr));
		break;
	case APB2:
		divider = FIELD_GET(RCC_D2CFGR_D2PPRE2_MASK, readl(&regs->d2cfgr));
		break;
	case APB3:
		divider = FIELD_GET(RCC_D1CFGR_D1PPRE_MASK, readl(&regs->d1cfgr));
		break;
	case APB4:
		divider = FIELD_GET(RCC_D3CFGR_D3PPRE_MASK, readl(&regs->d3cfgr));
		break;
	default:
		/* Only the four internal bus selectors are valid. */
		unreachable();
	}

	return divider < 4 ? 1 : BIT(divider - 3);
}

static u32 stm32_get_timer_rate(struct stm32_clk *priv, u32 sysclk,
				enum apb apb)
{
	struct stm32_rcc_regs *regs = priv->rcc_base;
	u32 psc = stm32_get_apb_psc(regs, apb);

	if (readl(&regs->cfgr) & RCC_CFGR_TIMPRE)
		/*
		 * if APB prescaler is configured to a
		 * division factor of 1, 2 or 4
		 */
		switch (psc) {
		case 1:
		case 2:
		case 4:
			return sysclk;
		case 8:
			return sysclk / 2;
		case 16:
			return sysclk / 4;
		default:
			log_err("unexpected prescaler value (%d)\n", psc);
			return 0;
		}
	else
		switch (psc) {
		case 1:
			return sysclk;
		case 2:
		case 4:
		case 8:
		case 16:
			return sysclk / (psc / 2);
		default:
			log_err("unexpected prescaler value (%d)\n", psc);
			return 0;
		}
};

static ulong stm32_get_sys_rate(struct stm32_rcc_regs *regs, u32 source)
{
	switch (source) {
	case RCC_CFGR_SW_PLL1:
		return stm32_get_PLL_rate(regs, PLL1, PLL_P);
	case RCC_CFGR_SW_HSE:
		return stm32_get_rate(regs, HSE);
	case RCC_CFGR_SW_CSI:
		return stm32_get_rate(regs, CSI);
	case RCC_CFGR_SW_HSI:
		return stm32_get_rate(regs, HSI);
	}

	log_err("invalid system clock source %u\n", source);
	return -EINVAL;
}

static u32 stm32_ahb_divisor(u32 field)
{
	static const u16 prescalers[] = { 2, 4, 8, 16, 64, 128, 256, 512 };

	return field < 8 ? 1 : prescalers[field - 8];
}

static ulong stm32_clk_get_rate(struct clk *clk)
{
	struct stm32_clk *priv = dev_get_priv(clk->dev);
	struct stm32_rcc_regs *regs = priv->rcc_base;
	u32 source = FIELD_GET(RCC_CFGR_SWS_MASK, readl(&regs->cfgr));
	ulong sysclk = stm32_get_sys_rate(regs, source);
	u32 d1cfgr, gate_offset;

	if (!sysclk || IS_ERR_VALUE(sysclk))
		return sysclk;

	dev_dbg(clk->dev, "system clock: source = %d freq = %ld\n",
		source, sysclk);

	d1cfgr = readl(&regs->d1cfgr);
	sysclk /= stm32_ahb_divisor(FIELD_GET(RCC_D1CFGR_D1CPRE_MASK, d1cfgr));
	sysclk /= stm32_ahb_divisor(FIELD_GET(RCC_D1CFGR_HPRE_MASK, d1cfgr));

	gate_offset = clk_map[clk->id].gate_offset;

	dev_dbg(clk->dev, "clk->id=%ld gate_offset=0x%x sysclk=%ld\n",
		clk->id, gate_offset, sysclk);

	switch (gate_offset) {
	case RCC_AHB3ENR:
		if (clk->id == KERN_CLK_ID(SDMMC1_CK))
			return stm32_get_sdmmc_rate(regs);
		if (clk->id == KERN_CLK_ID(FMC_CK))
			return stm32_get_memory_rate(regs,
				FIELD_GET(RCC_D1CCIPR_FMCSRC_MASK,
					  readl(&regs->d1ccipr)), sysclk);
		if (clk->id == KERN_CLK_ID(QUADSPI_CK))
			return stm32_get_memory_rate(regs,
				FIELD_GET(RCC_D1CCIPR_QSPISRC_MASK,
					  readl(&regs->d1ccipr)), sysclk);
		return sysclk;
		break;

	case RCC_AHB2ENR:
		if (clk->id == KERN_CLK_ID(SDMMC2_CK))
			return stm32_get_sdmmc_rate(regs);
		return sysclk;
		break;

	case RCC_AHB1ENR:
	case RCC_AHB4ENR:
		return sysclk;
		break;

	case RCC_APB3ENR:
		return sysclk / stm32_get_apb_psc(regs, APB3);

	case RCC_APB4ENR:
		return sysclk / stm32_get_apb_psc(regs, APB4);

	case RCC_APB1LENR:
	case RCC_APB1HENR:
		/* special case for GPT timers */
		switch (clk->id + PERIF_BANK) {
		case TIM14_CK:
		case TIM13_CK:
		case TIM12_CK:
		case TIM7_CK:
		case TIM6_CK:
		case TIM5_CK:
		case TIM4_CK:
		case TIM3_CK:
		case TIM2_CK:
			return stm32_get_timer_rate(priv, sysclk, APB1);
		}

		dev_dbg(clk->dev,
			"system clock: freq after APB1 prescaler = %ld\n",
			sysclk);

		return (sysclk / stm32_get_apb_psc(regs, APB1));
		break;

	case RCC_APB2ENR:
		/* special case for timers */
		switch (clk->id + PERIF_BANK) {
		case TIM17_CK:
		case TIM16_CK:
		case TIM15_CK:
		case TIM8_CK:
		case TIM1_CK:
			return stm32_get_timer_rate(priv, sysclk, APB2);
		}

		if (clk->id == KERN_CLK_ID(USART1_CK) ||
		    clk->id == KERN_CLK_ID(USART6_CK))
			return stm32_get_usart16_rate(regs,
				FIELD_GET(RCC_D2CCIP2R_USART16SEL_MASK,
					  readl(&regs->d2ccip2r)),
				sysclk / stm32_get_apb_psc(regs, APB2));

		dev_dbg(clk->dev,
			"system clock: freq after APB2 prescaler = %ld\n",
			sysclk);

		return (sysclk / stm32_get_apb_psc(regs, APB2));

		break;

	default:
		dev_err(clk->dev, "unexpected gate_offset value (0x%x)\n",
			gate_offset);
		return -EINVAL;
		break;
	}
}

static int stm32_clk_enable(struct clk *clk)
{
	struct stm32_clk *priv = dev_get_priv(clk->dev);
	struct stm32_rcc_regs *regs = priv->rcc_base;
	u32 gate_offset;
	u32 gate_bit_index;
	unsigned long clk_id = clk->id;
	int ret;

	if (clk_id == KERN_CLK_ID(USB2OTG_CK)) {
		setbits_le32(&regs->cr, RCC_CR_HSI48ON);
		ret = stm32_clk_wait(clk->dev, &regs->cr, RCC_CR_HSI48RDY,
				     RCC_CR_HSI48RDY);
		if (ret)
			return ret;

		clrsetbits_le32(&regs->d2ccip2r, RCC_D2CCIP2R_USBSEL_MASK,
				FIELD_PREP(RCC_D2CCIP2R_USBSEL_MASK,
					   RCC_D2CCIP2R_USBSEL_HSI48));
		/* USB2 uses the internal FS PHY, not ULPI. */
		clrbits_le32(&regs->ahb1lpenr, RCC_AHB1LPENR_USB2OTGHSULPILPEN);
	}

	gate_offset = clk_map[clk_id].gate_offset;
	gate_bit_index = clk_map[clk_id].gate_bit_idx;

	dev_dbg(clk->dev, "clkid=%ld gate offset=0x%x bit_index=%d name=%s\n",
		clk->id, gate_offset, gate_bit_index,
		clk_map[clk_id].name);

	setbits_le32(&regs->cr + (gate_offset / 4), BIT(gate_bit_index));

	return 0;
}

static int stm32_clk_probe(struct udevice *dev)
{
	struct stm32_clk *priv = dev_get_priv(dev);
	struct udevice *syscon;
	fdt_addr_t addr;
	int err;

	addr = dev_read_addr(dev);
	if (addr == FDT_ADDR_T_NONE)
		return -EINVAL;

	priv->rcc_base = (struct stm32_rcc_regs *)addr;

	/* get corresponding syscon phandle */
	err = uclass_get_device_by_phandle(UCLASS_SYSCON, dev,
					   "st,syscfg", &syscon);

	if (err) {
		dev_err(dev, "unable to find syscon device\n");
		return err;
	}

	priv->pwr_regmap = syscon_get_regmap(syscon);
	if (!priv->pwr_regmap) {
		dev_err(dev, "unable to find regmap\n");
		return -ENODEV;
	}

	return configure_clocks(dev);
}

static int stm32_clk_of_xlate(struct clk *clk,
			struct ofnode_phandle_args *args)
{
	if (args->args_count != 1) {
		dev_dbg(clk->dev, "Invalid args_count: %d\n", args->args_count);
		return -EINVAL;
	}

	if (args->args_count) {
		clk->id = args->args[0];
		/*
		 * this computation convert DT clock index which is used to
		 * point into 2 separate clock arrays (peripheral and kernel
		 * clocks bank) (see include/dt-bindings/clock/stm32h7-clks.h)
		 * into index to point into only one array where peripheral
		 * and kernel clocks are consecutive
		 */
		if (clk->id >= KERN_BANK) {
			clk->id = KERN_CLK_ID(clk->id);
		} else {
			clk->id -= PERIF_BANK;
		}
	} else {
		clk->id = 0;
	}

	dev_dbg(clk->dev, "clk->id %ld\n", clk->id);

	return 0;
}

#if IS_ENABLED(CONFIG_CMD_CLK) && !IS_ENABLED(CONFIG_XPL_BUILD)
static void stm32_clk_dump_rate(const char *name, ulong rate, const char *source)
{
	if (IS_ERR_VALUE(rate))
		printf(" %-16s  error (%ld)   %s\n", name, (long)rate, source);
	else if (!rate)
		printf(" %-16s  %12s   %s\n", name, "-", "not ready / disabled");
	else
		printf(" %-16s  %12lu   %s\n", name, rate, source);
}

static void stm32_clk_dump_bus(const char *name, ulong parent_rate,
			       const char *parent, u32 divisor)
{
	char source[24];

	snprintf(source, sizeof(source), "%s / %u", parent, divisor);
	stm32_clk_dump_rate(name, IS_ERR_VALUE(parent_rate) ?
			    parent_rate : parent_rate / divisor, source);
}

static void stm32_clk_dump(struct udevice *dev)
{
	static const char * const sys_parents[] = { "HSI", "CSI", "HSE", "PLL1_P" };
	static const char * const osc_parents[] = { "HSI", "CSI", "HSE", "none" };
	static const char * const mem_parents[] = { "HCLK", "PLL1_Q", "PLL2_R", "PER_CK" };
	static const char * const usart_parents[] = {
		"PCLK2", "PLL2_Q", "PLL3_Q", "HSI", "CSI", "LSE", "none", "none",
	};
	struct stm32_clk *priv = dev_get_priv(dev);
	struct stm32_rcc_regs *regs = priv->rcc_base;
	u32 cr = readl(&regs->cr), d1cfgr = readl(&regs->d1cfgr);
	u32 d1ccipr = readl(&regs->d1ccipr), pllcfgr = readl(&regs->pllcfgr);
	u32 sys_src = FIELD_GET(RCC_CFGR_SWS_MASK, readl(&regs->cfgr));
	u32 pll_src = FIELD_GET(RCC_PLLCKSELR_PLLSRC_MASK, readl(&regs->pllckselr));
	u32 per_src = FIELD_GET(RCC_D1CCIPR_CKPERSEL_MASK, d1ccipr);
	u32 fmc_src = FIELD_GET(RCC_D1CCIPR_FMCSRC_MASK, d1ccipr);
	u32 qspi_src = FIELD_GET(RCC_D1CCIPR_QSPISRC_MASK, d1ccipr);
	u32 usart_src = FIELD_GET(RCC_D2CCIP2R_USART16SEL_MASK, readl(&regs->d2ccip2r));
	u32 cpu_div = stm32_ahb_divisor(FIELD_GET(RCC_D1CFGR_D1CPRE_MASK, d1cfgr));
	u32 hclk_div = stm32_ahb_divisor(FIELD_GET(RCC_D1CFGR_HPRE_MASK, d1cfgr));
	u32 apb1_div = stm32_get_apb_psc(regs, APB1);
	u32 apb2_div = stm32_get_apb_psc(regs, APB2);
	u32 apb3_div = stm32_get_apb_psc(regs, APB3);
	u32 apb4_div = stm32_get_apb_psc(regs, APB4);
	ulong sysclk = stm32_get_sys_rate(regs, sys_src);
	ulong cpu = IS_ERR_VALUE(sysclk) ? sysclk : sysclk / cpu_div;
	ulong hclk = IS_ERR_VALUE(cpu) ? cpu : cpu / hclk_div;
	ulong pclk2 = IS_ERR_VALUE(hclk) ? hclk : hclk / apb2_div;
	ulong rate;
	enum stm32_pll pll;
	enum pll_output output;
	char name[16];

	printf(" %-16s  %12s   %s\n", "Clock", "Rate (Hz)", "Source");
	stm32_clk_dump_rate("HSE", cr & RCC_CR_HSERDY ?
			    stm32_get_rate(regs, HSE) : 0,
			    cr & RCC_CR_HSEBYP ? "external clock" : "external crystal");
	stm32_clk_dump_bus("HSI", cr & RCC_CR_HSIRDY ? STM32_HSI_RATE : 0,
			   "internal RC", BIT(stm32_get_HSI_divider(regs)));
	stm32_clk_dump_rate("CSI", cr & RCC_CR_CSIRDY ? STM32_CSI_RATE : 0,
			    "internal RC");
	stm32_clk_dump_rate("HSI48", cr & RCC_CR_HSI48RDY ? 48000000 : 0,
			    "internal RC");
	stm32_clk_dump_rate("LSE", readl(&regs->bdcr) & RCC_BDCR_LSERDY ?
			    stm32_get_rate(regs, LSE) : 0, "external oscillator");
	stm32_clk_dump_rate("LSI", readl(&regs->csr) & RCC_CSR_LSIRDY ? 32000 : 0,
			    "internal RC (nominal)");

	for (pll = PLL1; pll < PLL_COUNT; pll++) {
		for (output = PLL_P; output <= PLL_R; output++) {
			rate = 0;
			if ((cr & (RCC_CR_PLL1RDY << (2 * pll))) &&
			    stm32_pll_output_enabled(pllcfgr, pll, output))
				rate = stm32_get_PLL_rate(regs, pll, output);

			snprintf(name, sizeof(name), "PLL%u_%c", pll + 1, "PQR"[output]);
			stm32_clk_dump_rate(name, rate, osc_parents[pll_src]);
		}
	}

	stm32_clk_dump_rate("SYSCLK", sysclk, sys_src < ARRAY_SIZE(sys_parents) ?
			    sys_parents[sys_src] : "invalid");
	stm32_clk_dump_bus("CPU", sysclk, "SYSCLK", cpu_div);
	stm32_clk_dump_bus("HCLK", cpu, "CPU", hclk_div);
	stm32_clk_dump_bus("PCLK1", hclk, "HCLK", apb1_div);
	stm32_clk_dump_bus("PCLK2", hclk, "HCLK", apb2_div);
	stm32_clk_dump_bus("PCLK3", hclk, "HCLK", apb3_div);
	stm32_clk_dump_bus("PCLK4", hclk, "HCLK", apb4_div);
	stm32_clk_dump_rate("APB1 timers", IS_ERR_VALUE(hclk) ? hclk :
			    stm32_get_timer_rate(priv, hclk, APB1), "HCLK (TIMPRE)");
	stm32_clk_dump_rate("APB2 timers", IS_ERR_VALUE(hclk) ? hclk :
			    stm32_get_timer_rate(priv, hclk, APB2), "HCLK (TIMPRE)");
	stm32_clk_dump_rate("PER_CK", per_src == 3 ? 0 :
			    stm32_get_per_rate(regs, per_src), osc_parents[per_src]);
	stm32_clk_dump_rate("USART1/6 kernel", usart_src >= 6 ? 0 :
			    stm32_get_usart16_rate(regs, usart_src, pclk2),
			    usart_parents[usart_src]);
	stm32_clk_dump_rate("FMC kernel", stm32_get_memory_rate(regs, fmc_src, hclk),
			    mem_parents[fmc_src]);
	stm32_clk_dump_rate("QUADSPI kernel", stm32_get_memory_rate(regs, qspi_src, hclk),
			    mem_parents[qspi_src]);
	stm32_clk_dump_rate("SDMMC kernel", stm32_get_sdmmc_rate(regs),
			    d1ccipr & RCC_D1CCIPR_SDMMCSEL ? "PLL2_R" : "PLL1_Q");
}
#endif

static struct clk_ops stm32_clk_ops = {
	.of_xlate	= stm32_clk_of_xlate,
	.enable		= stm32_clk_enable,
	.get_rate	= stm32_clk_get_rate,
#if IS_ENABLED(CONFIG_CMD_CLK) && !IS_ENABLED(CONFIG_XPL_BUILD)
	.dump		= stm32_clk_dump,
#endif
};

U_BOOT_DRIVER(stm32h7_clk) = {
	.name			= "stm32h7_rcc_clock",
	.id			= UCLASS_CLK,
	.ops			= &stm32_clk_ops,
	.probe			= stm32_clk_probe,
	.priv_auto	= sizeof(struct stm32_clk),
	.flags			= DM_FLAG_PRE_RELOC,
};
