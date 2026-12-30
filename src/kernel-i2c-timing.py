# kernel-i2c-timing.py <kernel tree>: camera and NFC buses (hsi2c) at 400 kHz instead of 11 kHz.
# The 4.19 driver writes SCL low/high as bit masks (0xFF, 0xF0), as newer chips want them. Exynos 7570 reads them as plain counts:
# (255+240)*12/66.6 MHz = 89 us per bit; measured 2026-12-25: 4.12 ms per 4-byte message. Formula below = the phone's stock 3.18 driver.
import sys
p=sys.argv[1]+'/drivers/i2c/busses/i2c-exynos5.c'; s=open(p).read()
if 'J3 plain count timing' not in s:
    a='''	ipclk = (unsigned int)clk_get_rate(i2c->rate_clk);

'''; assert s.count(a)==1
    s=s.replace(a,a+'''	/* J3 plain count timing: Exynos 7570 takes SCL low and high as counts, not as masks */
	if (mode == HSI2C_FAST_SPD && of_machine_is_compatible("samsung,exynos7570")) {
		u32 flt, div, sum = 0, hi, lo;

		op_clk = i2c->fs_clock ? i2c->fs_clock : HSI2C_FS_TX_CLOCK;
		/* ipclk / op_clk = (div + 1) * (lo + hi + 2) + 2 * ((flt + 3) - (flt + 3) % (div + 1)) */
		flt = ((readl(i2c->regs + HSI2C_CONF) >> 16) & 0x7) + 3;
		if (ipclk / op_clk <= 2 * flt + 6)
			return -EINVAL;
		for (div = 0; div < 256; div++) {
			sum = (ipclk / op_clk - 2 * flt + (flt % (div + 1)) * 2) / (div + 1);
			if (sum < 512)
				break;
		}
		if (div == 256 || sum <= 4)
			return -EINVAL;
		sum -= 2;
		hi = sum / 3;
		lo = sum - hi;
		writel(lo << 24 | lo << 16 | lo << 8, i2c->regs + HSI2C_TIMING_FS1);
		writel((lo / 2) << 24 | 0xF << 16 | lo << 8 | hi, i2c->regs + HSI2C_TIMING_FS2);
		writel(div << 16 | sum, i2c->regs + HSI2C_TIMING_FS3);
		writel(lo / 2, i2c->regs + HSI2C_TIMING_SLA);
		dev_dbg(i2c->dev, "J3 timing: ipclk %u, div %u, low %u, high %u\\n", ipclk, div, lo, hi);
		return 0;
	}

'''); open(p,'w').write(s)
print('hsi2c: plain count timing')
