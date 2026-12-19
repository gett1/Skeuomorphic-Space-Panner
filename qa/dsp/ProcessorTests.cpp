#include "PluginProcessor.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace
{
thread_local bool inProcess = false;
thread_local unsigned allocations = 0;
thread_local unsigned deallocations = 0;

void require(bool passed, const char* message)
{
    if (!passed)
    {
        std::cerr << "FAIL " << message << '\n';
        std::exit(1);
    }
}

void set(GettoneSpacePannerProcessor& processor, const char* id, float value)
{
    auto* p = processor.treeState.getParameter(id);
    require(p != nullptr, id);
    p->setValueNotifyingHost(p->convertTo0to1(value));
}

void process(GettoneSpacePannerProcessor& processor, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;
    const auto previous = allocations;
    const auto previousFrees = deallocations;
    inProcess = true;
    processor.processBlock(buffer, midi);
    inProcess = false;
    require(previous == allocations && previousFrees == deallocations,
            "callback allocated or freed memory");
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            require(std::isfinite(buffer.getSample(ch, i)), "nonfinite callback output");
}

void fill(juce::AudioBuffer<float>& block, float sample)
{
    block.clear();
    for (int ch = 0; ch < block.getNumChannels(); ++ch)
        std::fill_n(block.getWritePointer(ch), block.getNumSamples(), sample);
}

void checkSmoothing()
{
    GettoneSpacePannerProcessor p;
    constexpr int rate = 48000;
    p.prepareToPlay(rate, 64);
    juce::AudioBuffer<float> block(2, 64);
    fill(block, 0.125f);
    process(p, block);
    set(p, "inGain", 6.0f);
    const float endpoint = 0.125f * juce::Decibels::decibelsToGain(6.0f);
    float previous = 0.125f;
    for (int segment = 0; segment < 16; ++segment)
    {
        fill(block, 0.125f);
        process(p, block);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float sample = block.getSample(0, i);
            require(sample >= previous - 1e-6f && sample - previous < 0.00015f, "gain ramp continuity");
            previous = sample;
        }
    }
    require(std::abs(previous - endpoint) < 1e-6f, "gain ramp endpoint");

    set(p, "sendMode", 1.0f);
    for (int segment = 0; segment < 16; ++segment)
    {
        fill(block, 0.125f);
        process(p, block);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float sample = block.getSample(0, i);
            require(sample <= previous + 1e-6f && previous - sample < 0.00030f, "SEND ramp continuity");
            previous = sample;
        }
    }
    require(previous == 0.0f, "SEND excludes the direct path");
    std::cout << "PASS sample-rate based gain and SEND smoothing\n";
}

void checkState()
{
    GettoneSpacePannerProcessor source;
    GettoneSpacePannerProcessor target;
    set(source, "posZ", 0.72f);
    set(source, "width", 0.32f);
    set(source, "erLevel", 0.54f);
    set(source, "revSize", 0.5f);
    juce::MemoryBlock bytes;
    source.getStateInformation(bytes);
    target.setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
    require(target.copyPannerState().hasProperty("dspRevision"), "new state is tagged");
    require(source.copyPannerState().isEquivalentTo(target.copyPannerState()), "parameter state round trip");
    target.replacePannerState(juce::ValueTree("INVALID"));
    require(source.copyPannerState().isEquivalentTo(target.copyPannerState()), "invalid preset ignored");

    auto legacy = source.copyPannerState();
    legacy.removeProperty("dspRevision", nullptr);
    legacy.removeChild(legacy.getChildWithProperty("id", "erLevel"), nullptr);
    target.replacePannerState(legacy);
    require(!target.copyPannerState().hasProperty("dspRevision"), "unversioned preset retains legacy policy");
    require(target.treeState.getRawParameterValue("erLevel")->load() == 0.5f, "unversioned partial ER default");
    target.replacePannerState(source.copyPannerState());
    require(source.copyPannerState().isEquivalentTo(target.copyPannerState()), "return to alpha state");
    std::cout << "PASS tagged and legacy state, partial legacy preset and invalid state\n";
}

void checkSpatialCorrection()
{
    const auto reflect = [](int rate, float sourceY, float nodeY, int revision)
    {
        GettoneSpacePannerProcessor p;
        set(p, "posY", sourceY);
        set(p, "sendMode", 1.0f);
        set(p, "erLevel", 1.0f);
        for (int i = 1; i <= 4; ++i)
        {
            set(p, ("node" + std::to_string(i) + "X").c_str(), 0.5f);
            set(p, ("node" + std::to_string(i) + "Y").c_str(), nodeY);
        }
        auto state = p.copyPannerState();
        state.setProperty("dspRevision", revision, nullptr);
        require(p.replacePannerState(state), "select stored DSP revision for impulse fixture");
        p.prepareToPlay(rate, rate / 10);
        juce::AudioBuffer<float> block(2, rate / 10);
        block.clear();
        block.setSample(0, 0, 0.2f);
        block.setSample(1, 0, 0.2f);
        process(p, block);
        const auto* channel = block.getReadPointer(0);
        const auto first = std::find_if(channel, channel + block.getNumSamples(),
                                        [](float x) { return std::abs(x) > 1e-5f; });
        return static_cast<int>(first - channel);
    };
    for (int hz : { 44100, 48000, 96000 })
    {
        require(std::abs(reflect(hz, 1.0f, 0.0f, 3) - hz * 0.005f) < 1.1f, "corrected upper node arrives at 5 ms");
        require(std::abs(reflect(hz, 1.0f, 1.0f, 3) - hz * 0.045f) < 1.1f, "corrected far node arrives at 45 ms");
        require(std::abs(reflect(hz, -1.0f, 1.0f, 3) - hz * 0.005f) < 1.1f, "corrected lower node arrives at 5 ms");
        require(std::abs(reflect(hz, 1.0f, 0.0f, 2) - hz * 0.045f) < 1.1f, "RC2 geometry still matches saved projects");
    }

    auto measure = [](int revision, float wetOnly, float er)
    {
        GettoneSpacePannerProcessor p;
        set(p, "erLevel", er);
        set(p, "sendMode", wetOnly);
        set(p, "revSize", 0.1f);
        for (int i = 1; i <= 4; ++i)
        {
            set(p, ("node" + std::to_string(i) + "X").c_str(), 0.5f);
            set(p, ("node" + std::to_string(i) + "Y").c_str(), 0.5f);
        }
        auto state = p.copyPannerState();
        state.setProperty("dspRevision", revision, nullptr);
        require(p.replacePannerState(state), "set DSP revision for coherent ER fixture");
        constexpr int fs = 48000, blockSize = 128;
        p.prepareToPlay(fs, blockSize);
        juce::AudioBuffer<float> block(2, blockSize);
        float peak = 0.0f;
        for (int n = 0; n < fs / 2; n += blockSize)
        {
            for (int i = 0; i < blockSize; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    block.setSample(ch, i, 0.65f * std::sin(juce::MathConstants<double>::twoPi * 1000.0 * (n + i) / fs));
            process(p, block);
            if (n > 512) peak = std::max(peak, block.getMagnitude(0, 0, blockSize));
        }
        return peak;
    };
    require(measure(2, 0.0f, 1.0f) > 1.19f, "RC2 keeps its original coherent ER increase");
    require(std::abs(measure(3, 0.0f, 1.0f) - 0.65f) < 1e-4f, "new early reflection budget preserves input peak for a coherent sum");
    require(std::abs(measure(3, 0.0f, 0.0f) - 0.65f) < 1e-6f, "zero ER keeps direct path unity");
    require(measure(2, 1.0f, 1.0f) == measure(3, 1.0f, 1.0f), "SEND excludes coherent dry attenuation");

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ssp::ReflectionTapSlew tap;
        const float initial = static_cast<float>((5.0 + 40.0 * std::sqrt(2.0) * 0.1) * rate / 1000.0);
        const float distant = static_cast<float>((5.0 + 40.0 * std::sqrt(2.0) * 1.5) * rate / 1000.0);
        float previous = tap.next(initial);
        require(previous == initial, "tap initializes at geometric target without ramping from zero");
        const int roomRamp = static_cast<int>(0.020 * rate);
        const int sampleLimit = static_cast<int>(0.180 * rate);
        for (int i = 0; i < sampleLimit; ++i)
        {
            const float coefficient = std::min(1.0f, static_cast<float>(i + 1) / roomRamp);
            const float time = tap.next(initial + (distant - initial) * coefficient);
            const float step = 1.0f - (time - previous);
            require(step >= 0.499f && step <= 1.501f, "reflection read head strictly advances");
            previous = time;
        }
        require(std::abs(previous - distant) < 0.003f, "worst room jump settles within 180 ms");
        tap.reset();
        require(tap.next(initial) == initial, "tap reset starts at current geometry");
    }
    std::cout << "PASS corrected/RC2 reflection geometry, coherent peak budget, SEND and bounded delay motion\n";
}

void checkSparseStateAndLegacyTail()
{
    GettoneSpacePannerProcessor p;
    const auto original = p.copyPannerState();
    require(static_cast<int>(original.getProperty("dspRevision")) == 3, "new states use corrected reflection revision");
    set(p, "posZ", 0.91f);
    set(p, "outGain", 12.0f);
    set(p, "erLevel", 0.73f);
    juce::ValueTree partial("PARAMETERS");
    juce::ValueTree child("PARAM");
    child.setProperty("id", "posX", nullptr);
    child.setProperty("value", 0.45f, nullptr);
    partial.appendChild(child, nullptr);
    require(p.replacePannerState(partial), "accept historical sparse state deterministically");
    require(p.treeState.getRawParameterValue("posZ")->load() == 0.0f, "missing depth reverts to factory");
    require(p.treeState.getRawParameterValue("outGain")->load() == 0.0f, "missing gain cannot leak across presets");
    require(p.treeState.getRawParameterValue("erLevel")->load() == 0.5f, "missing legacy ER keeps legacy default");
    require(!p.copyPannerState().hasProperty("dspRevision"), "unversioned state remains unversioned");
    const auto valid = p.copyPannerState();
    for (const auto* invalid : { "garbage1", "nan", "100", "0.5oops", "inf", "1e", "1e1000" })
    {
        auto wrong = partial.createCopy();
        wrong.getChild(0).setProperty("value", invalid, nullptr);
        require(!p.replacePannerState(wrong), "reject malformed known parameter value");
        require(p.copyPannerState().isEquivalentTo(valid), "failed partial load leaves current state unchanged");
    }
    for (const auto* tag : { "4", "19", "-1", "3tail" })
    {
        auto wrong = partial.createCopy();
        wrong.setProperty("dspRevision", tag, nullptr);
        require(!p.replacePannerState(wrong), "future or malformed DSP revision rejected");
        require(p.copyPannerState().isEquivalentTo(valid), "failed revision check leaves current state unchanged");
    }
    auto duplicate = partial.createCopy();
    duplicate.appendChild(child.createCopy(), nullptr);
    require(!p.replacePannerState(duplicate), "reject duplicate recognized parameter");
    require(p.copyPannerState().isEquivalentTo(valid), "duplicate load leaves current state unchanged");

    set(p, "posZ", 1.0f);
    set(p, "sendMode", 1.0f);
    p.prepareToPlay(48000, 128);
    juce::AudioBuffer<float> audio(2, 128);
    float sustained = 0.0f;
    for (int i = 0; i < 375; ++i)
    {
        audio.clear();
        if (i == 0)
        {
            audio.setSample(0, 0, 0.18f);
            audio.setSample(1, 0, 0.18f);
        }
        process(p, audio);
        if (i > 120) sustained = std::max(sustained, audio.getMagnitude(0, 0, 128));
    }
    require(sustained > 1e-5f, "1.1.1 path produces audible decay after dry input");
    require(p.getTailLengthSeconds() == ssp::SpatialEngine::tailSeconds, "legacy tail advertised to host");
    std::cout << "PASS deterministic sparse presets, atomic invalid rejection and legacy tail reporting\n";
}

void checkPresetActions()
{
    GettoneSpacePannerProcessor processor;
    const auto factory = processor.copyPannerState();
    juce::TemporaryFile workspace;
    const auto folder = workspace.getFile();
    require(folder.createDirectory().wasOk(), "temporary preset folder");
    const auto preset = folder.getChildFile("Example.xml");
    const auto invalid = folder.getChildFile("Invalid.xml");
    const auto blocked = folder.getChildFile("Blocked.xml");
    require(blocked.createDirectory().wasOk(), "directory at the requested preset path");
    require(invalid.replaceWithText("<PARAMETERS><PARAM id=\"unknown\" value=\"1\"/></PARAMETERS>"),
            "write invalid preset fixture");

    set(processor, "posZ", 0.73f);
    set(processor, "inGain", 7.0f);
    const auto edited = processor.copyPannerState();
    require(processor.savePresetFile(preset), "save valid XML preset");
    const auto savedBytes = preset.loadFileAsString();
    require(savedBytes.isNotEmpty(), "save produced XML");
    require(!processor.savePresetFile(blocked), "directory destination rejected");
    require(!processor.savePresetFile(preset.getChildFile("Missing.xml")), "file as parent rejected");
    require(preset.loadFileAsString() == savedBytes, "failed save preserves existing preset");
    require(!processor.loadPresetFile(invalid), "unknown parameter state rejected");
    require(processor.copyPannerState().isEquivalentTo(edited), "failed load preserves DSP state");

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    juce::ComboBox* presetSelector = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* combo = dynamic_cast<juce::ComboBox*>(child); combo && combo->getItemText(0) == "Default")
            presetSelector = combo;
    require(presetSelector != nullptr, "preset menu available");
    for (int repeat = 0; repeat < 2; ++repeat)
    {
        require(processor.loadPresetFile(preset), "saved preset can be recalled");
        require(processor.copyPannerState().isEquivalentTo(edited), "loaded preset matches its saved state");
        presetSelector->setSelectedId(1, juce::sendNotificationSync);
        require(processor.copyPannerState().isEquivalentTo(factory), "Default restores every factory parameter");
        require(presetSelector->getSelectedId() == 0, "Default can be triggered again");
    }
    editor.reset();
    require(folder.deleteRecursively(), "remove temporary preset fixtures");
    std::cout << "PASS preset menu events, repeatable factory recall, save, reopen and failure paths\n";
}

void checkDelay()
{
    using namespace ssp_safety;
    ReadPosition p {};
    require(readPosition(0, 100, 0.25f, p) && p.first == 99 && p.second == 0
            && p.fraction == 0.75f, "wrap and fractional interpolation indices");
    require(readPosition(99, 100, 99.0f, p) && p.first == 0 && p.second == 1
            && p.fraction == 0.0f, "full-range offset");
    require(!readPosition(0, 100, 100.0f, p) && !readPosition(0, 100, -1.0f, p)
            && !readPosition(0, 100, std::numeric_limits<float>::infinity(), p), "delay bounds");
    std::cout << "PASS circular delay integrity\n";
}

void checkBlockInvariance()
{
    GettoneSpacePannerProcessor a, b;
    for (auto* p : { &a, &b })
    {
        p->prepareToPlay(48000, 256);
        set(*p, "posZ", 0.8f);
        set(*p, "erLevel", 0.75f);
    }

    std::mt19937 rng(704);
    std::uniform_real_distribution<float> noise(-0.2f, 0.2f);
    juce::AudioBuffer<float> input(2, 24000);
    for (int i = 0; i < input.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            input.setSample(ch, i, noise(rng));

    for (int start : { 0, 8000, 16000 })
    {
        const float x = static_cast<float>(start) / 8000.0f - 1.0f;
        for (auto* p : { &a, &b })
        {
            set(*p, "posX", x);
            set(*p, "theme", static_cast<float>(start) / 8000.0f);
        }
        auto render = [&](GettoneSpacePannerProcessor& p, int chunk)
        {
            juce::AudioBuffer<float> result(2, 8000);
            for (int i = 0; i < 8000; i += chunk)
            {
                const int size = std::min(chunk, 8000 - i);
                juce::AudioBuffer<float> buffer(2, size);
                for (int ch = 0; ch < 2; ++ch)
                    buffer.copyFrom(ch, 0, input, ch, start + i, size);
                process(p, buffer);
                for (int ch = 0; ch < 2; ++ch)
                    result.copyFrom(ch, i, buffer, ch, 0, size);
            }
            return result;
        };
        auto small = render(a, 31);
        auto large = render(b, 617);
        for (int ch = 0; ch < 2; ++ch)
            require(std::equal(small.getReadPointer(ch), small.getReadPointer(ch) + 8000,
                               large.getReadPointer(ch)), "automation block subdivision invariance");
    }
    std::cout << "PASS variable chunks and preset/position changes at identical sample positions\n";
}

void checkStress()
{
    GettoneSpacePannerProcessor p;
    std::mt19937 rng(96203);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
    for (double rate : { 44100., 48000., 88200., 96000., 176400., 192000., 44100. })
    {
        p.releaseResources();
        p.prepareToPlay(rate, 128);
        for (int i = 0; i < 175; ++i)
        {
            set(p, "posX", signedUnit(rng));
            set(p, "posY", signedUnit(rng));
            set(p, "posZ", unit(rng));
            set(p, "theme", static_cast<float>(i % 5));
            set(p, "revSize", 0.1f + 1.4f * unit(rng));
            set(p, "width", unit(rng));
            set(p, "erLevel", unit(rng));
            set(p, "node1X", unit(rng));
            set(p, "node3Y", unit(rng));
            set(p, "inGain", 24.0f * signedUnit(rng));
            set(p, "outGain", 24.0f * signedUnit(rng));
            set(p, "sendMode", i % 3 == 0 ? 1.0f : 0.0f);
            set(p, "bypass", i % 11 == 0 ? 1.0f : 0.0f);
            const int size = (i % 11 == 0) ? i % 2 : 1 + static_cast<int>(rng() % 4096);
            juce::AudioBuffer<float> buffer(2, size);
            fill(buffer, i % 2 ? 0.35f : -0.3f);
            process(p, buffer);
        }
        std::cout << "PASS variable blocks, rapid automation, preset changes and RT allocation check at "
                  << rate << " Hz\n";
    }

    GettoneSpacePannerProcessor recovery;
    recovery.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> block(2, 512);
    for (const float invalid : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                                -std::numeric_limits<float>::infinity() })
    {
        fill(block, 0.1f);
        block.setSample(0, 5, invalid);
        process(recovery, block);
        require(block.getMagnitude(0, 512) == 0.0f, "invalid sample block is muted");
        fill(block, 0.1f);
        process(recovery, block);
        require(block.getSample(0, 0) == 0.0f && std::abs(block.getSample(0, 400) - 0.1f) < 1e-7f,
                "fault recovery fade");
    }

    for (int n = 0; n < 20; ++n)
    {
        recovery.releaseResources();
        recovery.prepareToPlay(192000.0, 2048);
        fill(block, 0.0f);
        process(recovery, block);
        require(block.getMagnitude(0, 512) == 0.0f, "silence after repeated prepare");
    }
    std::cout << "PASS nonfinite detection, fault recovery and repeated prepare\n";
}
}

#ifdef SSP_WRAP_ALLOCATOR
extern "C" void* __real_malloc(size_t);
extern "C" void* __real_calloc(size_t, size_t);
extern "C" void* __real_realloc(void*, size_t);
extern "C" void* __real_aligned_alloc(size_t, size_t);
extern "C" void __real_free(void*);

extern "C" void* __wrap_malloc(size_t n) { allocations += inProcess; return __real_malloc(n); }
extern "C" void* __wrap_calloc(size_t n, size_t s) { allocations += inProcess; return __real_calloc(n, s); }
extern "C" void* __wrap_realloc(void* p, size_t n) { allocations += inProcess; return __real_realloc(p, n); }
extern "C" void* __wrap_aligned_alloc(size_t a, size_t n) { allocations += inProcess; return __real_aligned_alloc(a, n); }
extern "C" void __wrap_free(void* p) { deallocations += inProcess && p != nullptr; __real_free(p); }

void* operator new(size_t n)
{
    if (void* p = __wrap_malloc(n != 0 ? n : 1)) return p;
    throw std::bad_alloc();
}

void* operator new[](size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { __wrap_free(p); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, size_t) noexcept { ::operator delete(p); }

void* operator new(size_t n, std::align_val_t align)
{
    const auto a = static_cast<size_t>(align);
    if (void* p = __wrap_aligned_alloc(a, ((std::max(n, size_t{1}) + a - 1) / a) * a)) return p;
    throw std::bad_alloc();
}

void* operator new[](size_t n, std::align_val_t align) { return ::operator new(n, align); }
void operator delete(void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete(void* p, size_t, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, size_t, std::align_val_t) noexcept { ::operator delete(p); }
#endif

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    checkDelay();
    checkState();
    checkPresetActions();
    checkSmoothing();
    checkSpatialCorrection();
    checkSparseStateAndLegacyTail();
    checkBlockInvariance();
    checkStress();
}
