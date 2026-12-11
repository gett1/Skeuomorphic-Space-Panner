"""Offline PCM measurement; never plays audio."""
import array, math, sys, wave
from pathlib import Path
audit=Path('audit')
def load(label):
    with wave.open(str(audit/(label+'.wav')),'rb') as w:
        sr=w.getframerate(); sw=w.getsampwidth()
        assert w.getnchannels()==2 and w.getcomptype()=='NONE'
        assert w.getnframes()>=sr*59
        raw=w.readframes(w.getnframes())
    scale=float(1<<(8*sw-1))
    if sw in (2,4):
        a=array.array('h' if sw==2 else 'i'); a.frombytes(raw)
        if sys.byteorder!='little': a.byteswap()
        vals=array.array('f',(x/scale for x in a))
    else:
        vals=array.array('f',(int.from_bytes(raw[i:i+sw],'little',signed=True)/scale for i in range(0,len(raw),sw)))
    return sr,vals
def stats(label,require_safe=True):
    sr,v=load(label)
    last=max(map(abs,v[-2*sr:]))
    peak=max(map(abs,v))
    recovered=max(map(abs,v[2*sr*3:2*sr*7//2]))
    loud=sum(max(abs(v[i]),abs(v[i+1]))>=.999 for i in range(2*sr*2,len(v),2))
    print(label,'rate=',sr,'peak=',peak,'last_sec=',last,'recovery_peak=',recovered,'fullscale_after_2s=',loud,flush=True)
    if require_safe:
        assert peak<.9 and loud==0 and last<.001 and recovered>.005, f'Regression failed: {label}'
    return sr,v
if sys.argv[1]=='clean':
    for sr in (44100,48000,96000):
        a,orig=stats('original_'+str(sr),False)
        b,new=stats('fixed_'+str(sr))
        assert a==b==sr and len(orig)==len(new)
        peak_delta=max(abs(x-y) for x,y in zip(orig,new))
        rms=math.sqrt(sum((x-y)**2 for x,y in zip(orig,new))/len(new))
        print(f'A/B {sr}: delta_peak={peak_delta:.9g} delta_RMS={rms:.9g}',flush=True)
        assert peak_delta<.03 and rms<.001,'Unexpected audible-path difference'
else:
    for mode in ('tap_nan','lowpass_inf','reverb_nan','prelimiter_max'):
        stats('fault_'+mode)
print('All requested audio criteria passed.')
