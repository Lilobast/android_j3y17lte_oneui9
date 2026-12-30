# One UI 9 (Android 17) for the Galaxy J3 2017 (SM-J330F/FN/G/DS, j3y17lte)

Scripts, patches and helper programs of an experimental port: the system of the Galaxy S24 FE (One UI 9) on top of the 4.19 kernel, Mesa/Panfrost and vendor
part of our [LineageOS 24 port](https://github.com/Lilobast/android_j3y17lte_build/tree/lineage-24.0). **Not for daily use.**

**No Samsung files are in here.** You need the donor firmware yourself, and what's built from it contains Samsung's copyrighted software.

| Where | What |
|---|---|
| `scripts/s1-*` | unpack the donor firmware, check that it can run on a Cortex-A53 |
| `scripts/s2-*` | put the image together (`s2-all.sh`: assemble, patch, image), boot image, checks before every flash (`s2-verify.sh`), emulator, TWRP zip |
| `src/kernel-*.py`, `src/*/` | kernel changes as patch scripts; the finished kernel source is in [android_kernel_samsung_exynos7570](https://github.com/Lilobast/android_kernel_samsung_exynos7570), branch `oneui9` |
| `src/camera`, `src/mfc`, `src/gnss`, `src/ril`, `src/power` | camera HAL, hardware video, GPS, modem adapter, battery values |
| `src/dexpatch`, `src/fade`, `src/gralloc`, `src/pin` | interface speed: the same look with less work for the graphics chip, code kept in memory |
| `TESTERS.md` | install and test guide |

The scripts have the paths of our own PC in them (`/mnt/e/Home/AI/LOS_J3/oneui9`, `~/oneui9`, `~/los24`) and expect a built LineageOS 24 tree next to them.
They are published to show what was changed, not as a build that runs anywhere at the push of a button.

Our own code: GPL-2.0 for everything that goes into the kernel, Apache-2.0 for the rest, unless a file says otherwise.

Left out on purpose, although the scripts call them: the replacement for one Samsung class (`FadeMask*.smali`), the decompiled stretch class, `s2-noknoxguard.py`, and every firmware or picture file.
