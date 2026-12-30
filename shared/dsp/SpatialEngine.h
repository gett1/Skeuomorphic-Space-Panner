#pragma once

#include <algorithm>
#include <JuceHeader.h>
#include "DspSafety.h"
#include "StereoMotion.h"

namespace ssp
{
// Delay is in samples. Bounding the change to +/- 0.5 per output
// sample keeps the interpolated read head moving forward (0.5x..1.5x).
class ReflectionTapSlew
{
public:
    void reset() noexcept { initialized = false; }

    float next(float target) noexcept
    {
        if (!initialized)
        {
            current = target;
            initialized = true;
        }
        else
            current += std::clamp(target - current, -0.5f, 0.5f);
        return current;
    }

private:
    float current = 0.0f;
    bool initialized = false;
};

class SpatialEngine
{
public:
    struct Controls
    {
        float x, y, depth, room, width, inputDb, outputDb, bypass, send, reflections;
        std::array<float, 8> nodes;
        int theme;
        float rotationDegrees = 0, stereoSpread = 0;
        bool directional = false; // Revision 4 only.
        bool correctedReflections = true; // State revision 3; false preserves revision 2.
    };

    static constexpr double tailSeconds = 15.0;

    void prepare(double newSampleRate)
    {
        sampleRate = static_cast<float>(newSampleRate);
        image.prepare(newSampleRate);
        delay.setSize(2, static_cast<int>(std::ceil(newSampleRate * 0.1)) + 2);
        for (auto& ramp : ramps) ramp.reset(newSampleRate, 0.02);
        for (auto& ramp : motion) ramp.reset(newSampleRate, 0.15);
        for (auto& ramp : damping) ramp.reset(newSampleRate, 0.10);
        elevationCoefficient = lowpassCoefficient(4500.0f);

        juce::Reverb::Parameters wetOnly;
        wetOnly.dryLevel = 0.0f;
        wetOnly.wetLevel = 1.0f / 3.0f; // JUCE scales the wet matrix by three.
        wetOnly.width = 1.0f;
        reverb.setParameters(wetOnly);
        reverb.setSampleRate(newSampleRate);
        reset();
    }

    void reset() noexcept
    {
        image.reset();
        delay.clear();
        reverb.reset();
        elevationLow.fill(0.0f);
        airLow.fill(0.0f);
        writePosition = 0;
        controlTick = 0;
        initialized = false;
        for (auto& tap : reflectionTaps) tap.reset();
    }

    bool process(juce::AudioBuffer<float>& buffer, const Controls& p) noexcept
    {
        updateTargets(p);
        image.target(p.rotationDegrees,p.stereoSpread);
        auto* left = buffer.getWritePointer(0);
        auto* right = buffer.getWritePointer(1);
        auto* delayL = delay.getWritePointer(0);
        auto* delayR = delay.getWritePointer(1);
        const int delaySize = delay.getNumSamples();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float inputL = left[i], inputR = right[i];
            const float inputGain = ramps[input].getNextValue();
            const float x = motion[0].getNextValue();
            const float y = motion[1].getNextValue();
            const float room = ramps[roomSize].getNextValue();
            const float atmosphere = ramps[airMix].getNextValue();
            const float airCoefficient = damping[0].getNextValue();
            const float directL = position(inputL * inputGain, 0, x, y, atmosphere, airCoefficient);
            const float directR = position(inputR * inputGain, 1, x, y, atmosphere, airCoefficient);

            if (!ssp_safety::safeSample(directL) || !ssp_safety::safeSample(directR))
                return false;
            delayL[writePosition] = directL;
            delayR[writePosition] = directR;

            float earlyL = 0.0f, earlyR = 0.0f;
            float earlyGainBound = 0.0f, rightBound = 0.0f;
            // ADV node coordinates increase down the screen; the XY pad's Y
            // increases upwards. Only newly created states correct the mapping.
            const float reflectionY = (1.0f + (p.correctedReflections ? -y : y)) * 0.5f;
            const float reflectionGain = ramps[reflections].getNextValue() / (4.0f * (1.0f + 1.5f * room));
            for (size_t node = 0; node < p.nodes.size(); node += 2)
            {
                const float nodeX = motion[node + 2].getNextValue();
                const float dx = (x + 1.0f) * 0.5f - nodeX;
                const float dy = reflectionY - motion[node + 3].getNextValue();
                auto& tap = reflectionTaps[node / 2];
                if (reflectionGain == 0.0f)
                {
                    if (p.correctedReflections) tap.reset();
                    continue;
                }

                const float distance = std::sqrt(dx * dx + dy * dy);
                const float targetSamples = (5.0f + 40.0f * distance * room) * (sampleRate * 0.001f);
                const float samples = p.correctedReflections ? tap.next(targetSamples) : targetSamples;
                ssp_safety::ReadPosition read {};
                if (!ssp_safety::readPosition(writePosition, delaySize, samples, read))
                    return false;

                const float gain = (1.0f - std::min(1.0f, 0.7f * distance)) * reflectionGain;
                // Absolute horizontal position steers each reflection. The two
                // squared weights sum to 2. Never delay one ear or invert phase.
                const float bias = p.directional ? 0.6f * (nodeX * 2.0f - 1.0f) : 0.0f;
                const float gl = p.directional ? gain * std::sqrt(1.0f - bias) : gain;
                const float gr = p.directional ? gain * std::sqrt(1.0f + bias) : gain;
                earlyGainBound += gl;
                rightBound += gr;
                earlyL += interpolate(delayL, read) * gl;
                earlyR += interpolate(delayR, read) * gr;
            }
            if (++writePosition == delaySize) writePosition = 0;

            const float reverbRoom = damping[1].getNextValue();
            const float reverbDamping = damping[2].getNextValue();
            if (controlTick == 0)
            {
                auto settings = reverb.getParameters();
                settings.roomSize = reverbRoom;
                settings.damping = reverbDamping;
                reverb.setParameters(settings);
            }
            controlTick = (controlTick + 1) % 32;

            float wetL = directL + earlyL, wetR = directR + earlyR;
            reverb.processStereo(&wetL, &wetR, 1);
            // Width applies only to the late field, as in the original plugin.
            const float mid = 0.5f * (wetL + wetR);
            const float side = 0.5f * (wetL - wetR) * ramps[width].getNextValue();
            const float tail = ramps[lateMix].getNextValue() * damping[3].getNextValue();
            const float direct = ramps[directMix].getNextValue() * (1.0f - ramps[send].getNextValue());
            const float outputGain = ramps[output].getNextValue();
            const float bypass = ramps[bypassMix].getNextValue();
            // Interpolation is a convex blend and taps have nonnegative gains.
            // Prevent the direct and early coefficients alone from summing to
            // > unity. This is linear gain allocation, not peak detection or
            // limiting, and is bypassed with ER off or on revision 2 recalls.
            // SEND has no direct contribution and therefore stays unscaled.
            const float coherentSum = direct + std::max(earlyGainBound, rightBound);
            float processedL, processedR;
            if (p.correctedReflections && coherentSum > 1.0f)
            {
                const float earlyHeadroom = 1.0f / coherentSum;
                processedL = ((directL * direct + earlyL) * earlyHeadroom + (mid + side) * tail) * outputGain;
                processedR = ((directR * direct + earlyR) * earlyHeadroom + (mid - side) * tail) * outputGain;
            }
            else
            {
                // Keep the literal original operations here for RC2, including
                // the compiler's floating-point contraction opportunities.
                processedL = (directL * direct + earlyL + (mid + side) * tail) * outputGain;
                processedR = (directR * direct + earlyR + (mid - side) * tail) * outputGain;
            }

            image.process(processedL,processedR);
            if (!ssp_safety::safeSample(processedL) || !ssp_safety::safeSample(processedR))
                return false;
            if (bypass != 1.0f)
            {
                left[i] = processedL * (1.0f - bypass) + inputL * bypass;
                right[i] = processedR * (1.0f - bypass) + inputR * bypass;
            }
        }
        return true;
    }

private:
    using Ramp = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    enum { input, output, roomSize, width, reflections, airMix, directMix, lateMix, send, bypassMix, rampCount };
    struct Room { float size, damping, cutoff; };
    static constexpr std::array<Room, 5> rooms {{
        { 0.8f, 0.45f, 16000.0f }, { 0.65f, 0.85f, 9000.0f },
        { 0.9f, 0.35f, 13000.0f }, { 0.98f, 0.1f, 18000.0f }, { 0.5f, 0.95f, 4500.0f }
    }};

    float lowpassCoefficient(float cutoff) const noexcept
    {
        return -std::expm1(-juce::MathConstants<float>::twoPi * std::min(cutoff, 0.49f * sampleRate) / sampleRate);
    }

    void set(Ramp& ramp, float target) const noexcept
    {
        if (initialized) ramp.setTargetValue(target);
        else ramp.setCurrentAndTargetValue(target);
    }

    void updateTargets(const Controls& p) noexcept
    {
        set(motion[0], p.x);
        set(motion[1], p.y);
        for (size_t i = 0; i < p.nodes.size(); ++i) set(motion[i + 2], p.nodes[i]);

        set(ramps[input], juce::Decibels::decibelsToGain(p.inputDb));
        set(ramps[output], juce::Decibels::decibelsToGain(p.outputDb));
        set(ramps[roomSize], p.room);
        set(ramps[width], p.width);
        set(ramps[reflections], p.reflections);
        set(ramps[airMix], p.depth);
        set(ramps[directMix], 1.0f - 0.85f * std::pow(p.depth, 0.8f));
        set(ramps[lateMix], 0.85f * std::pow(p.depth, 1.2f));
        set(ramps[send], p.send);
        set(ramps[bypassMix], p.bypass);

        const auto room = rooms[static_cast<size_t>(p.theme)];
        const float roomAmount = std::min(1.0f, p.room * room.size);
        set(damping[0], lowpassCoefficient(room.cutoff));
        set(damping[1], roomAmount);
        set(damping[2], room.damping);
        // JUCE maps room size to comb feedback in [0.70, 0.98]. The sum
        // of squared feedback repeats grows as 1 / (1 - feedback²).
        // Normalize the late return relative to feedback 0.8, with a
        // small margin for correlated stereo input and narrow presets.
        const float feedback = 0.70f + 0.28f * roomAmount;
        constexpr float referenceFeedback = 0.80f;
        const float returnGain = 0.9f * std::sqrt((1.0f - feedback * feedback)
                                                / (1.0f - referenceFeedback * referenceFeedback));
        set(damping[3], std::min(1.0f, returnGain));
        initialized = true;
    }

    float position(float signal, size_t channel, float x, float y, float atmosphere, float airCoefficient) noexcept
    {
        auto& elevation = elevationLow[channel];
        elevation += elevationCoefficient * (signal - elevation);
        const float elevationGain = y >= 0.0f ? y : 0.75f * y;
        const float shaped = signal + elevationGain * (signal - elevation);

        auto& air = airLow[channel];
        air += airCoefficient * (shaped - air);
        const float balance = channel == 0 ? x : -x;
        const float panGain = balance <= 0.0f ? 1.0f
            : balance >= 1.0f ? 0.0f : std::cos(juce::MathConstants<float>::halfPi * balance);
        return (shaped + atmosphere * (air - shaped)) * panGain;
    }

    static float interpolate(const float* samples, const ssp_safety::ReadPosition& read) noexcept
    {
        return samples[read.first] + read.fraction * (samples[read.second] - samples[read.first]);
    }

    float sampleRate = 44100.0f;
    float elevationCoefficient = 0.0f;
    bool initialized = false;
    int writePosition = 0;
    int controlTick = 0;
    std::array<Ramp, rampCount> ramps;
    std::array<Ramp, 10> motion;
    std::array<Ramp, 4> damping;
    std::array<float, 2> elevationLow {}, airLow {};
    std::array<ReflectionTapSlew, 4> reflectionTaps;
    juce::AudioBuffer<float> delay;
    StereoMotion image;
    juce::Reverb reverb;
};
}
