# kernel-hs400.py <kernel>: eMMC HS400 like Samsung's own kernel (low power mode + enhanced strobe, the J3's timing values).
# Fallback: if the first card start with HS400 fails, the next try leaves it out (HS200 as before). Off switch: kernel command line dw_mmc_exynos.j3_hs400=0
import sys
r=sys.argv[1]+'/'
p=r+'drivers/mmc/host/dw_mmc-exynos.c'; s=open(p).read()
def one(a,b):
    global s; assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
if 'j3_hs400' not in s:
    one('static void dw_mci_exynos_config_hs400(struct dw_mci *host, u32 timing)\n', '''/* J3: eMMC HS400. Off: HS200 as before */
static bool j3_hs400 = true;
module_param(j3_hs400, bool, 0444);
static bool j3_hs400_tried;

static void j3_hs400_check(struct dw_mci *host, u32 timing)
{
	struct mmc_host *mmc = host->slot ? host->slot->mmc : NULL;
	u32 hs400 = MMC_CAP2_HS400 | MMC_CAP2_HS400_ES;

	if (!mmc || mmc->card || !(mmc->caps2 & hs400) || !of_machine_is_compatible("samsung,exynos7570"))
		return;
	if (!j3_hs400) {
		mmc->caps2 &= ~hs400;
	} else if (timing == MMC_TIMING_MMC_HS400 || timing == MMC_TIMING_MMC_HS400_ES) {
		j3_hs400_tried = true;
	} else if (j3_hs400_tried && timing == MMC_TIMING_LEGACY) {	/* card start begins again: the one with HS400 failed */
		dev_err(host->dev, "HS400 failed at the first start, falling back to HS200\\n");
		mmc->caps2 &= ~hs400;
	}
}

static void dw_mci_exynos_config_hs400(struct dw_mci *host, u32 timing)
''')
    one('''			dqs |= (DWMCI_TXDT_CRC_TIMER_SET(0x32,
							 0x38) | DWMCI_RDDQS_EN |
				DWMCI_AXI_NON_BLOCKING_WRITE);
			strobe |= DWMCI_WD_DQS_DELAY_CTRL(0x40);
''','''			if (of_machine_is_compatible("samsung,exynos7570")) {	/* J3: values of the device tree, like 3.18 */
				dqs |= (DWMCI_TXDT_CRC_TIMER_SET(priv->hs400_tx_t_fastlimit,
								 priv->hs400_tx_t_initval) | DWMCI_RDDQS_EN |
					DWMCI_AXI_NON_BLOCKING_WRITE);
			} else {
				dqs |= (DWMCI_TXDT_CRC_TIMER_SET(0x32,
								 0x38) | DWMCI_RDDQS_EN |
					DWMCI_AXI_NON_BLOCKING_WRITE);
				strobe |= DWMCI_WD_DQS_DELAY_CTRL(0x40);
			}
''')
    one('	cclkin = clk_tbl[timing];\n','	j3_hs400_check(host, timing);\n	cclkin = clk_tbl[timing];\n')
    open(p,'w').write(s)
p=r+'arch/arm64/boot/dts/exynos/exynos7570-j3y17lte-panfrost-irq-emmc2.dts'; s=open(p).read()
if 'mmc-hs400' not in s:
    one('	mmc-hs200-1_8v;\n','''	mmc-hs200-1_8v;
	/* HS400, stock values (exynos7570-j3y17lte_common.dtsi); kernel command line dw_mmc_exynos.j3_hs400=0 turns it off */
	mmc-hs400-1_8v;
	mmc-hs400-enhanced-strobe;
	enable-ulp-mode;
	samsung,dw-mshc-txdt-crc-timer-fastlimit = <0x34>;
	samsung,dw-mshc-txdt-crc-timer-initval = <0x38>;
''')
    open(p,'w').write(s)
print('ok')
