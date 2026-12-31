# One UI 9 (Android 17) on the Galaxy J3 2017: test guide (test28 and newer)

**test40 and newer run faster than stock (CPU and memory): read `test43-tester-notes.md` (or the notes of your build) first.**

For the SM-J330F/FN/G/DS (`j3y17lte`) only. The installer refuses other phones. An experiment, **not for daily use**.

## Before
- TWRP on the phone, battery at 40 % or more, a USB cable and a PC with adb.
- In TWRP: back up **Boot, System, Data and EFS**, and copy the backup to the PC. Without an EFS backup, don't start.
- Know how to go back: TWRP, Wipe > Format Data, restore the backup.

## Install
1. TWRP > Wipe > Format Data (erases everything on the phone's storage), then Reboot > Recovery.
2. Copy the zip and flash it **right away**. After One UI 9 has run once, TWRP fills its own log until copying fails (about 15 minutes): restart TWRP if it acts strangely.
3. Reboot > System. The first start takes about 5 minutes. A start that isn't finished after 15 minutes goes back to TWRP by itself.
4. For adb: Settings > About phone > Software information, tap Build number 7 times; Developer options > USB debugging on (greyed out: switch off Auto Blocker in Security and privacy). Unlock the phone, unplug the cable and plug it back in, then tap "Always allow" and "Allow".

## Please test
Calls and SMS with a SIM, mobile data, GPS outside, Bluetooth audio, headphones, microphone, proximity sensor in a call, hotspot, a night of standby, long video recordings.

## Known problems
- Calls, mobile data and GPS are not proven. **Don't rely on it for emergency calls.**
- SELinux is permissive: less protected than a normal phone. No banking, no important accounts, no personal data.
- With a SIM card the phone does not go into deep sleep, so the battery drains faster. Without a SIM it sleeps.
- test40 and older: there is no setup wizard on the first start: the phone opens the home screen. Set language, Wi-Fi, date and screen lock yourself in Settings.
- Opening the quick settings can take about half a second before the panel moves.
- **Slow after opening Developer options (test37 and older):** Settings keeps running in a loop and takes about 40 % of the processor. Close Settings in the recent apps after using that page, or run `adb shell setprop logd.logpersistd.enable true` after each start. Fixed in test40.
- Samsung account, Knox, Pay, Secure Folder and other parts that need a genuine Samsung phone don't work.
- No updates over the air.

## Report
What you did, what happened, the time, model and variant. After a crash the phone lands in TWRP: `adb pull /proc/last_kmsg`. While running: `adb logcat -d > log.txt`. **Logs can hold your phone number, Wi-Fi names and position: look through them before you share them.**
