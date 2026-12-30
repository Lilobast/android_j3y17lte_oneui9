# fix-up.py <hidl12.h>: declares every up() overload before the template upVec() that calls them (two-phase name lookup); idempotent
import re,sys
p=sys.argv[1]; s=open(p).read(); mark='// forward declarations for upVec\n'
if mark not in s:
    d=re.findall(r'^inline ([\w:]+) up\((const [\w:]+&) \w+\) \{',s,re.M); t='template <typename I>\nauto upVec('
    assert s.count(t)==1 and len(d)==s.count(' up(const '),(s.count(t),len(d),s.count(' up(const '))
    s=s.replace(t,mark+''.join(f'inline {r} up({a});\n' for r,a in d)+'\n'+t); open(p,'w').write(s); print(len(d),'declarations')
# signal values: the J3's Android 9 modem software packs extra bits into them and uses -1 for "unknown"; Android then finds them invalid and shows no bars.
# Same clean-up as hardware/samsung/ril/libril/ril_service.cpp of LineageOS 18.1 (convertRilSignalStrengthToHal)
s=open(p).read()
if 'j3Asu' not in s:
    h='''// ---- signal strengths
inline int32_t j3Asu(int64_t v, int max) {  // 0..max, 99 = unknown
    if (v == INT_MAX) return INT_MAX;
    if (v < 0) return 99;
    v &= 0xff;
    return v == 99 || v == 255 ? 99 : v > max ? max : v;
}
inline int32_t j3Known(int64_t v) {  // -1 = unknown, other negative values are meant positive
    const int32_t n = static_cast<int32_t>(v);
    return n == -1 || n == INT_MAX || n == INT_MIN ? INT_MAX : n < 0 ? -n : n;
}
inline V1_0::GsmSignalStrength j3Clean(V1_0::GsmSignalStrength s) {
    s.signalStrength = j3Asu(static_cast<int32_t>(s.signalStrength), 31);
    return s;
}
inline V1_0::LteSignalStrength j3Clean(V1_0::LteSignalStrength s) {
    s.signalStrength = j3Asu(static_cast<int32_t>(s.signalStrength), 31);
    s.rsrp = j3Known(s.rsrp);
    s.rsrq = j3Known(s.rsrq);
    s.cqi = j3Known(s.cqi);
    return s;
}
inline V1_2::WcdmaSignalStrength j3Clean(V1_2::WcdmaSignalStrength s) {
    s.base.signalStrength = j3Asu(s.base.signalStrength, 31);
    return s;
}
'''
    def once(a,b,n=1):
        global s
        assert s.count(a)==n,(a,s.count(a)); s=s.replace(a,b)
    once('// ---- signal strengths\n',h); once('o.gsm = s.gw;','o.gsm = j3Clean(s.gw);'); once('o.gsm = s.gsm;','o.gsm = j3Clean(s.gsm);'); once('o.lte = s.lte;','o.lte = j3Clean(s.lte);',2); once('o.wcdma = s.wcdma;','o.wcdma = j3Clean(s.wcdma);')
    once('c.gsm[0].signalStrengthGsm}','j3Clean(c.gsm[0].signalStrengthGsm)}'); once('c.lte[0].signalStrengthLte}','j3Clean(c.lte[0].signalStrengthLte)}'); once('wcdma(c.wcdma[0].signalStrengthWcdma)}','j3Clean(wcdma(c.wcdma[0].signalStrengthWcdma))}')
    open(p,'w').write(s); print('signal values cleaned')
