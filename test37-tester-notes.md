# One UI 9 for the Galaxy J3 2017 (SM-J330FN) - test37, test build

**This build runs the phone faster than stock.** CPU 1430 MHz always, 1586 MHz while cool, short bursts of 1690 MHz (stock limit: 1430). Memory 830 MHz instead of 666. The GPU stays at stock. Tested on one phone only (30 minutes of load with checked calculations, no errors, 68 degrees at most). Your chip may differ, so don't use it as your only phone.

## Install (details: TESTERS.md)
1. In TWRP, back up Boot, System, Data and **EFS** and copy the backup to a PC. Without an EFS backup, don't start. Then Wipe > Format Data (erases everything).
2. Copy the zip to the phone, Install.
3. First start: about 5 minutes. If it isn't up after 15 minutes, the phone returns to TWRP by itself.
4. Root is optional: the KernelSU-Next zip (only for this exact build), or Magisk v31 or newer. Not both.

## If it freezes or restarts
- After two crashes in a row within 10 minutes of starting, the phone stays at stock speeds by itself.
- Switch off by hand, in TWRP > Advanced > Terminal: `touch /data/misc/o9cpu.off` (everything), `touch /data/misc/o9turbo.off` (only the turbo) or `touch /data/misc/o9mem.off` (only the memory).
- Back on: delete that file, and `/data/misc/o9speed.bad` if it exists.

## Not working or not proven
- SIM: calls, SMS, mobile data and the second SIM. GPS outdoors.
- No Play Store and no setup wizard yet.
- Standby battery use is still too high.

## Please report
- Freezes or restarts, and whether they stop with the speeds off.
- How warm the phone gets, and how smooth it feels compared with test28.
- Camera: photo, video, front flash, touching to focus. Headphones, NFC, Bluetooth sound.
