# Hardware H.264 decoding (MFC) for LOS 24
Made offline 2026-12-24. **Nothing here has run on the phone.** Checked in QEMU, see below.

## How it works
The Exynos 7570's MFC has no processor of its own. `mfc_fw.bin` (stock, 876344 bytes) is arm64 code that the kernel calls: once per command and once per hardware interrupt.
`s5p_mfc_hrvc.c` does this for the mainline-style `s5p-mfc` driver. The "registers" 0xF000-0xFFFF are a page of RAM shared with the firmware.
One UI 9 has the same unfinished driver (4.19), LOS 18.1/20 only the stock 3.18 driver: nothing to reuse except the stock source.

## Image
`los24/out/boot-mfc1-los24.img`, sha256 695050c6d5e2..., build **#901**. Compared with pf87: **config, device tree, ramdisk and header identical**, only `drivers/media/platform/s5p-mfc/` differs. Ends at 0x41b74000 (limit 0x43000000).
**Off by default**: opening `/dev/video0` or `video1` gives ENODEV without touching the hardware; no memory is taken. Switch: `echo 1 > /sys/module/s5p_mfc/parameters/hrvc` (gone after a reboot, so it can't loop) or `s5p_mfc.hrvc=1` on the command line (don't, until everything is tested).
Firmware file: `/vendor/firmware/mfc_fw.bin`, or parameter `hrvc_fw`. Wrong size or CRC32: refused. Samsung blob, `mfc_fw.bin` here is for the test only: never publish or commit it.

## Files
| file | what |
|---|---|
| `s5p_mfc_hrvc.c/.h`, `mfc-hrvc.py <kernel>` | the runner and the patch (own copy `~/los24-kernel/mfc-tree` only) |
| `build-mfc.sh <tag> [sync]` | build (-j5, nice 19) and compare with `REF=pf87`. `sync` first takes over the shared tree's sources |
| `mfct.c`, `mfct-build.sh`, `mk-ref.sh` | test tool; packs it and the videos into `t1`-`t6`; reference CRCs come from ffmpeg on the PC |
| `t0`-`t6` | phone tests, each under 50 s |
| `emu/` | `emu.sh`: the firmware alone; `kemu.sh`: the real kernel driver + firmware in QEMU (`emu-kernel.sh` builds the emulator-only kernel in `mfc-tree/out-emu`, never flash it) |
| `android/` | Codec2 component, below |

phase5's `mfcdec.c` is replaced by `mfct`: it cut every slice as a picture, and `test-25fps.h264` has two slices per picture.

## What QEMU showed
- Start, SYS_INIT and OPEN_INSTANCE of the real firmware answer without errors through the real driver (version 19-02-08, MFC 0xA0, longest call 0.33 ms).
- Loading at the fixed address, open/close/reopen, wrong file, switch off, a bus that never stops, and a failed header with a clean reopen afterwards all behave.
- **Not shown**, because there is no MFC in QEMU: power domain, clock, interrupt, DMA addresses, header parsing (error 0x8c = the bit reader never answers), decoding.

## Test order (stop at the first failure, never skip a step)
Before: pf87 image ready for the way back. Flash `boot-mfc1-los24.img`, wait 2 minutes, USB still there. If t0 does not list `/vendor/firmware/mfc_fw.bin`: `adb push mfc_fw.bin /data/local/tmp/`.
| run `bash pl.sh mfc mfc/...` | expect |
|---|---|
| `t0-off.sh 20` | `#901`, hrvc N, "No such device", 0xffffff8040000000 free |
| `t1-power.sh 40` | power on, reset, bus stop, power off. `reset done`, then `0 commands`; "FAIL open: Operation canceled" is right in t1 and t2 |
| `t2-fw.sh 40` | `INIT answer 12, error 0`, then `firmware 19-02-08 (E)` |
| `t3-open.sh 40` | twice open + `closed` |
| `t4-header.sh 40` | `picture 320x240`, min buffers 2 or more |
| `t5-decode.sh 40` | first 1, then 60 pictures: `RESULT good` (every CRC as on the PC), irq > 0 |
| `t6-720p.sh 45` | 40 pictures, speed (10x), small video again: `RESULT good`, more than 30 per second |

"MFC stays powered" or "did not finish": the driver has locked itself, restart the phone before any other test (the scripts refuse until then).

## Can it hard-hang the phone?
Yes, in these steps; only a long press of the power key helps then, and the image itself still boots normally afterwards because the switch is off:
1. **t1, highest risk**: first access to MFC registers with this power/clock order. An access without clock or power hangs the bus. pf57 already did power on/off and register writes without a hang. Cutting power during a bus transfer would hang too: the driver first asks the bus to stop and leaves the power on if there is no answer.
2. **t4, t5**: first DMA. There is no working MMU in front of the MFC, so a wrong address would write into other memory: crash, or in the worst case damaged data in the page cache. Addresses all come from the 64 MB MFC area. That is why `sync` runs before each test.
3. t2: a firmware fault is a kernel crash: panic, restart into TWRP. A firmware loop costs one core at normal priority, gets a stop signal after about 2 s.

System sleep during decoding is written but not tested: keep the screen on in t4-t6.

## Android side
Sources: `external/v4l2_codec2` is in the tree and in the build graph. AOSP's decoder can't work with this driver: it wants DMABUF import, a picture queue before the header, `V4L2_BUF_FLAG_LAST` and physically contiguous gralloc buffers.
`android/V4L2Decoder.cpp/.h` replace it: the driver's own buffers, one copy per picture (41 MB/s at 720p30, from uncached memory: cost to be measured). `patch-c2.py` also gives fixed capabilities, because AOSP's query opens every `/dev/video*`, camera included.
Checked: all 6 affected files compile with the exact build flags (`c2-check.sh`, own copy; `ninja-cmd.py` gets the flags without Soong). **Not linked, not run.**

Only after t6 is good:
1. `c2-build.sh dry`, then `build` (existing graph, no .bp/.mk change; its dependencies such as libchrome were never built, so expect some hundred steps). Writes in `~/los24`: main session only.
2. On the phone: service and libraries from `android/out` to `/vendor/bin/hw`, `/vendor/lib64`; `media_codecs.xml` to `/vendor/etc`; the service's `.xml` to `/vendor/etc/vintf/manifest/`, its `.rc` to `/vendor/etc/init/`, the seccomp policy to `/vendor/etc/seccomp_policy/`; `ro.vendor.v4l2_codec2.decoder.supported.h264=true` (without it the service offers nothing).
3. `/dev/video0` is `0660 system camera` in ueventd: the service runs as `media`, so change it to `0660 media mediadrm`. The service needs a SELinux label with a domain transition or init won't start it; for the first try start it by hand from the root shell.
4. Going into the ROM (PRODUCT_PACKAGES, sepolicy, blob list) needs one full analysis.
