#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>

namespace ssp {
// Output matrix for the stereo mix. Angles refer to the L/R plane.
class StereoMotion {
    struct Section {
        float a=0, z=0;
        void tune(float frequency, float rate) noexcept {
            const float k=std::tan(juce::MathConstants<float>::pi*std::min(frequency/rate,0.44f));
            a=(k-1.0f)/(k+1.0f);
        }
        float allpass(float x) noexcept {
            const float y=a*x+z;
            z=x-a*y;
            return y;
        }
    };
    Section bass1,bass2;
    std::array<Section,6> diffuser;
    juce::SmoothedValue<float> angle, amount;
    bool started=false, filtering=false;
public:
    void prepare(double rate) noexcept {
        angle.reset(rate,0.025);
        amount.reset(rate,0.025);
        bass1.tune(170,float(rate));
        bass2.tune(170,float(rate));
        constexpr float poles[]={275,590,1150,2150,4200,8150};
        for(size_t i=0;i<diffuser.size();++i) diffuser[i].tune(poles[i],float(rate));
        reset();
    }
    void reset() noexcept {
        bass1.z=bass2.z=0;
        for(auto& stage:diffuser) stage.z=0;
        started=filtering=false;
    }
    void target(float degrees,float spread) noexcept {
        const auto radians=degrees*(juce::MathConstants<float>::pi/180.f);
        if(!started){
            angle.setCurrentAndTargetValue(radians);
            amount.setCurrentAndTargetValue(spread);
            started=true;
        }else{
            angle.setTargetValue(radians);
            amount.setTargetValue(spread);
        }
    }
    void process(float& l,float& r) noexcept {
        const float theta=angle.getNextValue(), width=amount.getNextValue();
        // A zero spread needs no filter bank. Clear stale state once when
        // the fade reaches zero so re-enabling never recalls a previous hit.
        float side=0.f;
        if(width!=0.f) {
            filtering=true;
            const float centre=0.5f*(l+r);
            const float high=0.5f*(centre-bass1.allpass(centre));
            float diffuse=0.5f*(high-bass2.allpass(high));
            for(auto& stage:diffuser) diffuse=stage.allpass(diffuse);
            side=0.55f*width*diffuse;
        } else {
            if(filtering) {
                bass1.z=bass2.z=0;
                for(auto& stage:diffuser) stage.z=0;
                filtering=false;
            }
            if(theta==0.f) return;
        }
        // Orthogonal rotation first. The added side pair cancels on fold-down.
        const float c=std::cos(theta),s=std::sin(theta);
        const float left=c*l-s*r+side;
        r=s*l+c*r-side;
        l=left;
    }
};
}
