# framelog-check.py <image framework dir> <donor framework dir>: framework.jar differs only inside the 82 bytes of the log line; same checksums
import sys, zipfile
n, o = (zipfile.ZipFile(x + '/framework.jar') for x in sys.argv[1:]); assert n.testzip() is None and n.namelist() == o.namelist()
for i in o.namelist(): assert n.getinfo(i).CRC == o.getinfo(i).CRC, i
a, b = n.read('classes4.dex'), o.read('classes4.dex'); assert len(a) == len(b); d = [k for k in range(len(a)) if a[k] != b[k] and k > 11]  # 8-11: checksum in the header
assert 40 < len(d) <= 82 and d[-1] - d[0] < 82 and a[d[0]:d[0] + 1] == b'\x29', (len(d), d[:3])
assert all(n.read(x) == o.read(x) for x in o.namelist() if x.endswith('.dex') and x != 'classes4.dex'); print('framework.jar:', len(d), 'bytes differ')
