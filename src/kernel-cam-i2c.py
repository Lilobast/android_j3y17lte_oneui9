# kernel-cam-i2c.py <kernel tree>: camera sensor bus (hsi2c_2) waits actively instead of sleeping after each message.
# RESULT 2026-12-25 on the phone: does NOT shorten the camera start (the bus itself runs at about 11 kHz, see notes-camera.md). Old reasoning:
# Measured on the phone 2026-12-25 (dmesg): 872 settings of the rear sensor took 3.1 and 3.5 s, 4 ms each instead of 0.12 ms on the wire: with all cores busy
# (an app starting) the sender waits for its next turn after every message. The driver has a polling mode; after a read it did not wait for the end of the
# transfer, added here (at most 200 us).
import sys
r=sys.argv[1]; p=r+'/arch/arm64/boot/dts/exynos/exynos7570-j3y17lte-camera.dtsi'; s=open(p).read()
i=s.index('hsi2c_2: hsi2c@138A0000 {'); a='\t\tsamsung,check-transdone-int;\n'; j=s.index(a,i); assert j<s.index('hsi2c_3:',i)
if 'samsung,polling-mode' not in s[i:s.index('hsi2c_3:',i)]: s=s[:j]+a+'\t\tsamsung,polling-mode;\n'+s[j+len(a):]; open(p,'w').write(s)
p=r+'/drivers/i2c/busses/i2c-exynos5.c'; s=open(p).read()
if 'J3 idle after read' not in s:
    a='''			if (ret == -EAGAIN) {
				dump_i2c_register(i2c);
				exynos5_i2c_reset(i2c);
				dev_warn(i2c->dev, "rx timeout\\n");
				return ret;
			}
'''; assert s.count(a)==1
    s=s.replace(a,a+'''			/* J3 idle after read: the last byte is in, the stop condition may still be on the wire */
			for (byte = 0; byte < 200; byte++) {
				trans_status = readl(i2c->regs + HSI2C_TRANS_STATUS);
				if ((trans_status & HSI2C_MAST_ST_MASK) == HSI2C_MASTER_ST_INIT)
					break;
				udelay(1);
			}
			writel(readl(i2c->regs + HSI2C_INT_STATUS), i2c->regs + HSI2C_INT_STATUS);
'''); open(p,'w').write(s)
print('camera sensor bus: active wait')
