#!/usr/bin/env python3
# seh-hooks.py <libradiocompat copy>: lets radio_seh.cpp see the answers first. Safe to run again.
import re,sys
D=sys.argv[1]; H={'sim/RadioResponse-sim.cpp':[('getIccCardStatus','onGetIccCardStatus',4),('setSimCardPower','onSetSimCardPower',3)],
 'messaging/RadioResponse-messaging.cpp':[('sendSms','onSendSms',2),('sendSmsExpectMore','onSendSmsExpectMore',2),('writeSmsToSim','onWriteSmsToSim',1)],
 'network/RadioResponse-network.cpp':[('getAvailableNetworks','onGetAvailableNetworks',1)]}
for f,hs in H.items():
    s=open(D+'/'+f).read(); s=re.sub(r'if \(!::j3seh::on\w+\(.*?\)\) (?=\w+Cb\(\))','',s) if 0 else s
    if 'radio_seh.h' in s: print(f,'already done'); continue
    for name,hook,n in hs:
        s,k=re.subn(r'( +)(\w+Cb\(\)->'+name+r'Response\((.*?)\);)',lambda m: f'{m[1]}if (!::j3seh::{hook}({m[3]})) {m[2]}',s,flags=re.S)
        assert k>=1 and k<=n,(f,name,k); print(f,name,k)
    s='#include "radio_seh.h"\n'+s; open(D+'/'+f,'w').write(s)
