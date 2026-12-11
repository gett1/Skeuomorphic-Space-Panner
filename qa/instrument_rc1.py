"""Diagnostic source only; clean artifact is captured before this runs."""
from pathlib import Path
p=Path('macos/Source/PluginProcessor.cpp')
s=p.read_text()
assert 'DspSafety.h' in s and 'SSP_QA_INJECTION' not in s
s=s.replace('#include <algorithm>','#include <algorithm>\n#include <cstdio>\n#include <cstdlib>\n// SSP_QA_INJECTION: NEVER DISTRIBUTE',1)
code=r'''
    bool qaInject(const char* stage, int frames, float rate, float& sample)
    {
        const char* mode=std::getenv("SSP_QA_MODE");
        if (!mode || std::strcmp(mode,stage)!=0) return false;
        static long long count=0;
        static bool fired=false;
        if (fired) return false;
        count+=frames;
        if (count < static_cast<long long>(rate)) return false;
        fired=true;
        if (std::strcmp(stage,"lowpass_inf")==0) sample=std::numeric_limits<float>::infinity();
        else if (std::strcmp(stage,"prelimiter_max")==0) sample=std::numeric_limits<float>::max();
        else sample=std::numeric_limits<float>::quiet_NaN();
        std::fprintf(stderr,"SSP_QA_INJECTED %s\n",stage);
        std::fflush(stderr);
        return true;
    }
'''
s=s.replace('namespace\n{','namespace\n{'+code,1)
a='            float tapR = dDataR[id1] + frac * (dDataR[id2] - dDataR[id1]);'
assert s.count(a)==1
s=s.replace(a,a+'\n            if (i==0) qaInject("tap_nan",1,currentSampleRate,tapR);',1)
for anchor,mode in [('    fxChain.template get<0>().process(context);','lowpass_inf'),('    fxChain.template get<1>().process(context);','reverb_nan'),('    buffer.applyGain(juce::Decibels::decibelsToGain(outGainDB));','prelimiter_max')]:
    assert s.count(anchor)==1
    s=s.replace(anchor,anchor+'\n    qaInject("'+mode+'",buffer.getNumSamples(),currentSampleRate,buffer.getWritePointer(1)[0]);',1)
p.write_text(s)
print('Disposable instrumented RC1 prepared.')
