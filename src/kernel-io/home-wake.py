# home-wake.py <kernel tree>: the home button wakes the phone from deep sleep (gpa0-4 = wake-up interrupt). Without it only the power key did (user, 2026-12-26).
import sys
p=sys.argv[1]+'/arch/arm64/boot/dts/exynos/exynos7570-j3y17lte-input.dtsi'; s=open(p).read(); a='			linux,code = <KEY_HOMEPAGE>;\n'
if a+'			wakeup-source;' not in s: assert s.count(a)==1; open(p,'w').write(s.replace(a,a+'			wakeup-source;\n'))
print('home: wakeup-source')
