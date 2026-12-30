#!/usr/bin/env python3
# fake-gen.py: fake_gen.inc = every radio@1.2 method that fake_radio.cpp does not write itself, answered with "ok" or "not supported"
import re,os
M=os.path.expanduser('~/oneui9/agents/ril/m3/'); own=open('/mnt/e/Home/AI/LOS_J3/oneui9/src/ril/fake_radio.cpp').read()
OK=set('''sendDeviceState setIndicationFilter setIndicationFilter_1_2 setSignalStrengthReportingCriteria setLinkCapacityReportingCriteria setInitialAttachApn setDataProfile setDataAllowed setBandMode
setPreferredNetworkType setNetworkSelectionModeAutomatic setLocationUpdates reportStkServiceIsRunning setGsmBroadcastConfig setGsmBroadcastActivation reportSmsMemoryStatus cancelPendingUssd setMute setTTYMode
setSimCardPower setSimCardPower_1_1 setCarrierInfoForImsiEncryption acknowledgeLastIncomingGsmSms deactivateDataCall deactivateDataCall_1_2 setUiccSubscription setCellInfoListRate setSuppServiceNotifications
setCallForward setCallWaiting setClir setFacilityLockForApp separateConnection conference explicitCallTransfer sendDtmf startDtmf stopDtmf startNetworkScan startNetworkScan_1_2 stopNetworkScan setAllowedCarriers setSmscAddress'''.split())
def meth(cls,v):
    s=re.sub(r'\s+',' ',open(M+f'hidl/android/hardware/radio/{v}/{cls}.h').read())
    return re.findall(r'virtual ::android::hardware::Return<void> (\w+)\(([^()]*)\)(?: override)? = 0;',s)
def split(a):
    res=[];d=0;c=''
    for x in a:
        d+=x=='<'; d-=x=='>'
        if x==',' and not d: res.append(c.strip()); c=''
        else: c+=x
    return res+([c.strip()] if c.strip() else [])
resp={}
for v in('1.0','1.1','1.2'):
    for n,a in meth('IRadioResponse',v): resp.setdefault(n,(v,split(a)))
seen=set(); out=[]
for v in('1.0','1.1','1.2'):
    for n,a in meth('IRadio',v):
        if n in seen or re.search(r'\b'+n+r'\(',own.split('//@@OWN')[1]): continue
        seen.add(n); ar=split(a); body='return Void();'
        for r in(n+'Response',re.sub(r'_1_\d$','',n)+'Response'):
            if r in resp:
                extra=''.join(', {}' for _ in resp[r][1][1:]); body=f'if (auto p = r()) return p->{r}(info(serial, {"E::NONE" if n in OK else "E::REQUEST_NOT_SUPPORTED"}){extra}); return Void();'; break
        q=re.sub(r'(?<![\w:])(\w+)(?= \w+$)',r'\1',a)
        out.append(f'    Return<void> {n}({a}) override {{ LOG(DEBUG) << "{n}"; {body} }}')
open(M+'fake_gen.inc','w').write('\n'.join(out)+'\n'); print(len(out),'generated methods')
