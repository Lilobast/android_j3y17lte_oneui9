# libril-signal.py <libril.so>: Samsung's libril (J3, Android 9) checks the modem's signal strength update for 56 bytes, but this modem program sends 76
# (libsec-ril.so, BuildSignalStrengthResponse: 0x4c; only Samsung's extra message 0x55f9 has 0x50). Every update was thrown away ("currentSignalStrengthInd_1_2: invalid response"), so the signal bars kept an old value.
# One byte: cmp r0, #0x38 -> cmp r0, #0x4c (what getSignalStrengthResponse in the same file checks). 0x50 was tried in t30b and is wrong.
import hashlib, os, sys
p = sys.argv[1]; b = bytearray(open(p, 'rb').read())
old = bytes.fromhex('002e63d0382861d10df108084c21')  # address 0x2f9e4: cmp r6,#0; beq; cmp r0,#0x38; bne; add.w r8,sp,#8; movs r1,#0x4c
new = old.replace(b'\x38\x28', b'\x4c\x28', 1)
if b.count(new) == 1 and not b.count(old): print('libril: already patched'); sys.exit()
assert hashlib.md5(b).hexdigest().startswith('7f1cdc22') and b.count(old) == 1, b.count(old)
o = b.index(old); b[o:o + len(old)] = new; m = os.stat(p).st_mode & 0o777; os.unlink(p); open(p, 'wb').write(b); os.chmod(p, m); print('libril: signal strength updates are accepted')
