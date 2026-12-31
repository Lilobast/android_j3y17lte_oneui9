# One UI 9 for the Galaxy J3 2017 (SM-J330FN) - test43, test build

**This build runs the phone faster than stock.** CPU 1430 MHz always, 1586 MHz while cool, short bursts of 1690 MHz (stock limit: 1430). Memory 830 MHz instead of 666. The GPU stays at stock. Tested on one phone only (30 minutes of load with checked calculations, no errors, 68 degrees at most). Your chip may differ, so don't use it as your only phone.

## New since test40
- Play Store, Google Play services, Galaxy Store and the setup wizard are included. Signing in and installing apps is not tested yet: please tell us.
- Smoother (frames per second on our phone, blur on, t42 -> now): Settings scrolling 47-48 -> 58-59, quick settings 43 -> 50, recent apps 44 -> 48. The look stays the same.
- Settings: lines for hardware the J3 doesn't have are gone (motion smoothness, fingerprint, face, eSIM and others). The model name is that of your phone.
- Screen modes Vivid/Natural and the colour settings use the J3's own display functions.

## Install (details: TESTERS.md)
1. In TWRP, back up Boot, System, Data and **EFS** and copy the backup to a PC. Without an EFS backup, don't start. Then Wipe > Format Data (erases everything).
2. Copy the zip to the phone, Install.
3. First start: about 5 minutes. If it isn't up after 15 minutes, the phone returns to TWRP by itself.
4. Root is optional: the KernelSU-Next zip (only for this exact build), or Magisk v31 or newer. Not both.
5. "Data of another system found": use Wipe > **Format Data**. The normal wipe leaves a file behind.

## If it freezes or restarts
- After two crashes in a row within 10 minutes of starting, the phone stays at stock speeds by itself.
- Switch off by hand, in TWRP > Advanced > Terminal: `touch /data/misc/o9cpu.off` (everything), `touch /data/misc/o9turbo.off` (only the turbo) or `touch /data/misc/o9mem.off` (only the memory).
- Back on: delete that file, and `/data/misc/o9speed.bad` if it exists.

## Not working or not proven
- Setup, Google sign-in page: the popup "Skip account setup?" looks squashed. Its Skip button works. Tell us about other web pages that look squashed.
- SIM: calls, SMS, mobile data and the second SIM. GPS outdoors.
- Standby battery use is still too high.

## Please report
- Setup wizard, Play Store and Galaxy Store: anything that stops or crashes.
- Freezes or restarts, and whether they stop with the speeds off.
- How warm the phone gets, and how smooth it feels compared with test28.
- Camera: photo, video, front flash, touching to focus. Headphones, NFC, Bluetooth sound.
