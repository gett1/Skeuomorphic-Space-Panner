#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DspSafety.h"
#include <algorithm>

namespace
{
    constexpr auto dspRevisionProperty = "dspRevision";
    bool readStateNumber(const juce::var& property, double& value)
    {
        const auto text = property.toString().trim();
        if (text.isEmpty() || text.length() > 64) return false;
        auto cursor = text.getCharPointer();
        if (*cursor == '+' || *cursor == '-') ++cursor;
        const auto digit = [](auto c) { return c >= '0' && c <= '9'; };
        bool mantissa = false;
        while (digit(*cursor)) { ++cursor; mantissa = true; }
        if (*cursor == '.')
        {
            ++cursor;
            while (digit(*cursor)) { ++cursor; mantissa = true; }
        }
        if (!mantissa) return false;
        if (*cursor == 'e' || *cursor == 'E')
        {
            ++cursor;
            if (*cursor == '+' || *cursor == '-') ++cursor;
            // Keep the exponent bounded before calling JUCE's number reader.
            int digits = 0;
            while (digit(*cursor)) { ++cursor; ++digits; }
            if (digits < 1 || digits > 3) return false;
        }
        if (!cursor.isEmpty()) return false;
        cursor = text.getCharPointer();
        value = juce::CharacterFunctions::readDoubleValue(cursor);
        return cursor.isEmpty() && std::isfinite(value);
    }
    bool safeBlock(const juce::AudioBuffer<float>& buffer, float limit = ssp_safety::maxInternalMagnitude) noexcept
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const auto* data = buffer.getReadPointer(ch);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                if (!ssp_safety::inRange(data[i], -limit, limit)) return false;
        }
        return true;
    }
}

GettoneSpacePannerProcessor::GettoneSpacePannerProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
    treeState(*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
    treeState.state.setProperty(dspRevisionProperty, static_cast<int>(DspRevision::directional), nullptr);
    factoryPreset = treeState.copyState();
    for (size_t i = 0; i < values.size(); ++i) values[i] = treeState.getRawParameterValue(parameterIds[i]);
}

GettoneSpacePannerProcessor::~GettoneSpacePannerProcessor() {}

const juce::String GettoneSpacePannerProcessor::getName() const { return JucePlugin_Name; }
bool GettoneSpacePannerProcessor::acceptsMidi() const { return false; }
bool GettoneSpacePannerProcessor::producesMidi() const { return false; }
bool GettoneSpacePannerProcessor::isMidiEffect() const { return false; }
double GettoneSpacePannerProcessor::getTailLengthSeconds() const
{
    // A legacy recall still runs the original reverb; reporting no tail can
    // cause a host to stop offline processing before that sound has decayed.
    return ssp::SpatialEngine::tailSeconds;
}
int GettoneSpacePannerProcessor::getNumPrograms() { return 1; }
int GettoneSpacePannerProcessor::getCurrentProgram() { return 0; }
void GettoneSpacePannerProcessor::setCurrentProgram(int) {}
const juce::String GettoneSpacePannerProcessor::getProgramName(int index)
{
    if (index == 0)
        return "Default";
    return {};
}
void GettoneSpacePannerProcessor::changeProgramName(int, const juce::String&) {}
void GettoneSpacePannerProcessor::releaseResources() { prepared = false; }

void GettoneSpacePannerProcessor::clearDspState() noexcept
{
    if (!prepared) return;
    spatialEngine.reset();
    legacyMotion.reset();
    delayBuffer.clear();
    delayWritePosition = 0;
    for (auto& filter : elevationFilters) filter.reset();
    fxChain.reset();
    safetyLimiter.reset();
    // Retain the last valid targets across host reset or fault recovery.
    // Never allow a non-finite target to survive a reset.
    const auto resetRamp = [](auto& ramp, float lo, float hi, float fallback)
    {
        const float target = ramp.getTargetValue();
        ramp.setCurrentAndTargetValue(ssp_safety::inRange(target, lo, hi) ? target : fallback);
    };
    resetRamp(smoothedX, -1.0f, 1.0f, 0.0f);
    resetRamp(smoothedY, -1.0f, 1.0f, 0.0f);
    resetRamp(smoothedZ, 0.0f, 1.0f, 0.0f);
    for (auto& node : smoothedNodes) resetRamp(node, 0.0f, 1.0f, 0.0f);
}

void GettoneSpacePannerProcessor::reset()
{
    clearDspState();
    faultLatched = false;
    recoveryRemaining = 0;
    peakL.store(0.0f); peakR.store(0.0f);
    for (auto& v : scopeL) v.store(0.0f, std::memory_order_relaxed);
    for (auto& v : scopeR) v.store(0.0f, std::memory_order_relaxed);
    scopeIndex.store(0, std::memory_order_release);
}

void GettoneSpacePannerProcessor::failClosed(juce::AudioBuffer<float>& buffer, bool dspTouched) noexcept
{
    buffer.clear();
    // Invalid upstream blocks/parameters cannot repeatedly clear a large
    // delay line if the DSP has already been reset and was not touched.
    if (!faultLatched || dspTouched) reset();
    faultLatched = true;
    recoveryRemaining = recoverySamples;
}

void GettoneSpacePannerProcessor::applyRecoveryFade(juce::AudioBuffer<float>& buffer) noexcept
{
    if (recoveryRemaining <= 0 || recoverySamples <= 0) return;
    const int count = std::min(recoveryRemaining, buffer.getNumSamples());
    if (count <= 0) return;
    const float start = 1.0f - static_cast<float>(recoveryRemaining) / recoverySamples;
    recoveryRemaining -= count;
    const float end = 1.0f - static_cast<float>(recoveryRemaining) / recoverySamples;
    buffer.applyGainRamp(0, count, start, end);
}

bool GettoneSpacePannerProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    return layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}
bool GettoneSpacePannerProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* GettoneSpacePannerProcessor::createEditor() { return new GettoneSpacePannerEditor(*this); }

juce::ValueTree GettoneSpacePannerProcessor::copyPannerState()
{
    return treeState.copyState();
}

bool GettoneSpacePannerProcessor::replacePannerState(const juce::ValueTree& state)
{
    if (!state.hasType(treeState.state.getType())) return false;
    const auto tag = state.getProperty(dspRevisionProperty, 0).toString().trim();
    if (tag != "0" && tag != "1" && tag != "2" && tag != "3" && tag != "4") return false;
    const auto revision = tag == "4" ? DspRevision::directional : tag == "3" ? DspRevision::corrected : tag == "2" ? DspRevision::rc2 : DspRevision::legacy;
    auto restored = state.createCopy();
    // APVTS otherwise leaves missing parameters at their values from the
    // current instance. Complete sparse presets from the correct factory
    // defaults, without migrating their audio engine or accepting bad numbers.
    const juce::Identifier idProperty("id");
    const juce::Identifier valueProperty("value");
    bool hasKnownValue = false;
    for (const auto* id : parameterIds)
    {
        juce::ValueTree recognized;
        for (const auto& child : state)
        {
            if (child.getProperty(idProperty).toString() != id) continue;
            if (recognized.isValid() || !child.hasType("PARAM") || !child.hasProperty(valueProperty))
                return false;
            recognized = child;
        }
        if (!recognized.isValid())
        {
            auto missing = factoryPreset.getChildWithProperty(idProperty, id).createCopy();
            if (!missing.isValid()) return false;
            if (revision == DspRevision::legacy && juce::String(id) == "erLevel")
                missing.setProperty(valueProperty, 0.5f, nullptr);
            restored.appendChild(missing, nullptr);
            continue;
        }
        hasKnownValue = true;
        double value = 0.0;
        const auto& range = treeState.getParameter(id)->getNormalisableRange();
        if (!readStateNumber(recognized.getProperty(valueProperty), value)
            || value < static_cast<double>(range.start) - 1e-7
            || value > static_cast<double>(range.end) + 1e-7)
            return false;
    }
    if (!hasKnownValue) return false;
    treeState.replaceState(restored);
    storedRevision.store(revision, std::memory_order_release);
    return true;
}

void GettoneSpacePannerProcessor::recallFactoryPreset()
{
    replacePannerState(factoryPreset.createCopy());
}

bool GettoneSpacePannerProcessor::loadPresetFile(const juce::File& file)
{
    if (const auto xml = juce::XmlDocument::parse(file))
    {
        const auto state = juce::ValueTree::fromXml(*xml);
        for (const auto* id : parameterIds)
            if (state.getChildWithProperty("id", id).hasProperty("value"))
                return replacePannerState(state);
    }
    return false;
}

bool GettoneSpacePannerProcessor::savePresetFile(const juce::File& file)
{
    if (!file.hasFileExtension("xml") || file.isDirectory())
        return false;

    const auto xml = copyPannerState().createXml();
    return xml->writeTo(file);
}

void GettoneSpacePannerProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    copyXmlToBinary(*copyPannerState().createXml(), destData);
}

void GettoneSpacePannerProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary(data, sizeInBytes))
        replacePannerState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorValueTreeState::ParameterLayout GettoneSpacePannerProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back(std::make_unique<juce::AudioParameterFloat>("posX", "Pos X", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("posY", "Pos Y", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("posZ", "Pos Z (Depth)", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("revSize", "Room Size", 0.1f, 1.5f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("width", "Stereo Width", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("inGain", "In Gain", -24.0f, 24.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("outGain", "Out Gain", -24.0f, 24.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("bypass", "Bypass", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("sendMode", "Send Mode", false));

    // 4 Punti di riflessione (Coordinate normalizzate da 0.0 a 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node1X", "Node 1 X", 0.0f, 1.0f, 0.1f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node1Y", "Node 1 Y", 0.0f, 1.0f, 0.1f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node2X", "Node 2 X", 0.0f, 1.0f, 0.9f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node2Y", "Node 2 Y", 0.0f, 1.0f, 0.1f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node3X", "Node 3 X", 0.0f, 1.0f, 0.1f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node3Y", "Node 3 Y", 0.0f, 1.0f, 0.9f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node4X", "Node 4 X", 0.0f, 1.0f, 0.9f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("node4Y", "Node 4 Y", 0.0f, 1.0f, 0.9f));

    // Livello mix delle Early Reflections
    params.push_back(std::make_unique<juce::AudioParameterFloat>("erLevel", "ER Level", 0.0f, 1.0f, 0.0f));

    juce::StringArray themes = { "Kawaii", "Dark Garage", "Tropical Beach", "Cosmic Void", "Vintage Wood Room" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>("theme", "Vibe", themes, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>("rotation", "Rotation", -45.0f, 45.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("spread", "Spread", 0.0f, 1.0f, 0.0f));
    return { params.begin(), params.end() };
}

void GettoneSpacePannerProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    prepared = false;
    faultLatched = false;
    recoveryRemaining = 0;
    // Avoid invalid sample rates and unbounded allocations supplied by a host.
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 768000.0
        || samplesPerBlock <= 0 || getTotalNumOutputChannels() != 2) return;
    currentSampleRate = (float)sampleRate;
    recoverySamples = std::max(1, static_cast<int>(sampleRate * 0.005));
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = samplesPerBlock;
    spec.numChannels = getTotalNumOutputChannels();

    spatialEngine.prepare(sampleRate);
    legacyMotion.prepare(sampleRate);
    processingRevision = storedRevision.load(std::memory_order_acquire);
    fxChain.prepare(spec);

    // Inizializza il nostro buffer custom (1 secondo di ritardo massimo in stereo)
    delayBuffer.setSize(getTotalNumOutputChannels(), (int)sampleRate + 2000);
    delayBuffer.clear();
    delayWritePosition = 0;

    for (auto& node : smoothedNodes) {
        node.reset(sampleRate, 0.15);
    }

    auto& airAbsorption = fxChain.template get<0>();
    airAbsorption.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    airAbsorption.setResonance(0.1f);

    for (auto& filter : elevationFilters) {
        filter.prepare(spec);
        filter.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        filter.setCutoffFrequency(juce::jmin(4500.0f, currentSampleRate * 0.49f));
        filter.setResonance(0.3f);
    }

    safetyLimiter.prepare(spec);
    safetyLimiter.setThreshold(-0.1f);
    safetyLimiter.setRelease(10.0f);

    smoothedX.reset(sampleRate, 0.15); smoothedY.reset(sampleRate, 0.15); smoothedZ.reset(sampleRate, 0.15);
    prepared = true;
}

void GettoneSpacePannerProcessor::processSpatial(juce::AudioBuffer<float>& buffer, DspRevision revision) noexcept
{
    const auto [x, y] = getPadPosition();
    const float themeValue = parameter(theme);
    ssp::SpatialEngine::Controls controls {
        x, y, parameter(depth), parameter(room), parameter(width), parameter(input), parameter(output),
        parameter(bypass), parameter(send), parameter(early), {}, 0, parameter(rotateIndex), parameter(spreadIndex), revision == DspRevision::directional, revision != DspRevision::rc2
    };

    using ssp_safety::inRange;
    if (!inRange(x, -1.0f, 1.0f) || !inRange(y, -1.0f, 1.0f)
        || !inRange(controls.depth, 0.0f, 1.0f) || !inRange(controls.room, 0.1f, 1.5f)
        || !inRange(controls.width, 0.0f, 1.0f) || !inRange(controls.inputDb, -24.0f, 24.0f)
        || !inRange(controls.outputDb, -24.0f, 24.0f) || !inRange(controls.bypass, 0.0f, 1.0f)
        || !inRange(controls.send, 0.0f, 1.0f) || !inRange(controls.reflections, 0.0f, 1.0f)
        || !inRange(controls.rotationDegrees,-45.f,45.f) || !inRange(controls.stereoSpread,0.f,1.f)
        || !inRange(themeValue, 0.0f, 4.0f))
    {
        failClosed(buffer, false);
        return;
    }

    controls.theme = static_cast<int>(themeValue);
    for (size_t i = 0; i < controls.nodes.size(); ++i)
    {
        controls.nodes[i] = parameter(firstNode + i);
        if (!inRange(controls.nodes[i], 0.0f, 1.0f))
        {
            failClosed(buffer, false);
            return;
        }
    }

    if (!spatialEngine.process(buffer, controls))
    {
        failClosed(buffer);
        return;
    }
    applyRecoveryFade(buffer);
    faultLatched = false;
    updateMeters(buffer);
}

void GettoneSpacePannerProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (!prepared || buffer.getNumChannels() != 2 || getTotalNumInputChannels() != 2
        || getTotalNumOutputChannels() != 2)
    { failClosed(buffer, false); return; }
    if (buffer.getNumSamples() == 0) return;
    if (const auto* playHead = getPlayHead())
    {
        const auto transport = playHead->getPosition();
        padPreview.transportPlaying.store(!transport || transport->getIsPlaying() || transport->getIsRecording(),
                                          std::memory_order_relaxed);
    }
    else
        padPreview.transportPlaying.store(true, std::memory_order_relaxed);
    if (!safeBlock(buffer)) { failClosed(buffer, false); return; }

    const auto revision = storedRevision.load(std::memory_order_acquire);
    if (revision != processingRevision)
    {
        clearDspState();
        processingRevision = revision;
    }
    if (revision != DspRevision::legacy)
    {
        processSpatial(buffer, revision);
        return;
    }

    // Preserve the exact FREE 1.1.1 signal path for unversioned recalls.
    const auto value = [this](const char* id) noexcept
    { return treeState.getRawParameterValue(id)->load(); };
    const float bypass = value("bypass");
    if (!ssp_safety::inRange(bypass, 0.0f, 1.0f)) { failClosed(buffer, false); return; }
    const bool isBypassed = bypass > 0.5f;
    if (isBypassed) {
        juce::dsp::AudioBlock<float> audioBlock(buffer);
        juce::dsp::ProcessContextReplacing<float> context(audioBlock);
        safetyLimiter.process(context);
        if (!safeBlock(buffer, 1.0f)) { failClosed(buffer); return; }
        applyRecoveryFade(buffer);
        faultLatched = false;
        peakL.store(buffer.getMagnitude(0, 0, buffer.getNumSamples()));
        peakR.store(buffer.getMagnitude(1, 0, buffer.getNumSamples()));
        return;
    }

    // Read each atomic parameter once. Validate before using it, especially
    // before converting the theme or a fractional delay to an integer.
    const float inGainDB = value("inGain"), outGainDB = value("outGain");
    const float sizeMultiplier = value("revSize"), stereoWidth = value("width");
    const float theme = value("theme"), send = value("sendMode"), erLevel = value("erLevel");
    const auto [x, y] = getPadPosition();
    const float z = value("posZ");
    const std::array<float, 8> nodes {{ value("node1X"), value("node1Y"),
        value("node2X"), value("node2Y"), value("node3X"), value("node3Y"),
        value("node4X"), value("node4Y") }};
    using ssp_safety::inRange;
    if (!inRange(inGainDB,-24.0f,24.0f) || !inRange(outGainDB,-24.0f,24.0f)
        || !inRange(sizeMultiplier,0.1f,1.5f) || !inRange(stereoWidth,0.0f,1.0f)
        || !inRange(theme,0.0f,4.0f) || !inRange(send,0.0f,1.0f)
        || !inRange(erLevel,0.0f,1.0f) || !inRange(x,-1.0f,1.0f)
        || !inRange(y,-1.0f,1.0f) || !inRange(z,0.0f,1.0f))
    { failClosed(buffer, false); return; }
    for (const float v : nodes)
        if (!inRange(v,0.0f,1.0f)) { failClosed(buffer, false); return; }
    const int themeChoice = static_cast<int>(theme);
    const bool sendMode = send > 0.5f;
    buffer.applyGain(juce::Decibels::decibelsToGain(inGainDB));
    if (!safeBlock(buffer)) { failClosed(buffer); return; }

    smoothedX.setTargetValue(x);
    smoothedY.setTargetValue(y);
    smoothedZ.setTargetValue(z);
    // Linear ramps can accumulate tiny rounding errors near endpoints.
    const float rawZ = smoothedZ.getCurrentValue();
    if (!ssp_safety::finite(rawZ)) { failClosed(buffer); return; }
    const float currentZ = juce::jlimit(0.0f, 1.0f, rawZ);
    for (size_t i = 0; i < nodes.size(); ++i) smoothedNodes[i].setTargetValue(nodes[i]);

    // Puntatori per il nostro Delay Buffer Circolare
    const int dBufSize = delayBuffer.getNumSamples();
    if (dBufSize <= 1 || delayBuffer.getNumChannels() != 2
        || delayWritePosition < 0 || delayWritePosition >= dBufSize)
    { failClosed(buffer); return; }
    auto* dDataL = delayBuffer.getWritePointer(0);
    auto* dDataR = delayBuffer.getNumChannels() > 1 ? delayBuffer.getWritePointer(1) : dDataL;

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        float curX = smoothedX.getNextValue();
        float curY = smoothedY.getNextValue();
        smoothedZ.getNextValue();

        float normSrcX = (curX + 1.0f) * 0.5f;
        float normSrcY = (curY + 1.0f) * 0.5f;

        float lDry = buffer.getSample(0, sample);
        float rDry = buffer.getSample(1, sample);

        // --- A. PANNING ORIGINALE ---
        float shelfGain = juce::jmap(curY, -1.0f, 1.0f, -1.0f, 1.5f);
        float lHigh = elevationFilters[0].processSample(1, lDry);
        float rHigh = elevationFilters[1].processSample(1, rDry);

        float theta = juce::MathConstants<float>::pi / 4.0f * (curX + 1.0f);
        float pannedL = (lDry + lHigh * shelfGain) * juce::dsp::FastMathApproximations::cos(theta);
        float pannedR = (rDry + rHigh * shelfGain) * juce::dsp::FastMathApproximations::sin(theta);

        if (!ssp_safety::safeSample(pannedL) || !ssp_safety::safeSample(pannedR))
        { failClosed(buffer); return; }

        // --- B. EARLY REFLECTIONS (Circular Buffer Custom) ---
        // Scriviamo l'audio nella posizione corrente della nostra "testina"
        dDataL[delayWritePosition] = pannedL;
        dDataR[delayWritePosition] = pannedR;

        float earlyRefL = 0.0f;
        float earlyRefR = 0.0f;

        for (int i = 0; i < 4; ++i)
        {
            float nodeX = smoothedNodes[i * 2].getNextValue();
            float nodeY = smoothedNodes[i * 2 + 1].getNextValue();

            float dx = normSrcX - nodeX;
            float dy = normSrcY - nodeY;
            float distance = std::sqrt(dx * dx + dy * dy);

            // Calcolo del ritardo
            float delayTimeMs = 5.0f + (distance * 40.0f) * sizeMultiplier;
            float delaySamples = delayTimeMs * (currentSampleRate / 1000.0f);

            float erDamping = 1.0f / (1.0f + sizeMultiplier * 1.5f);
            float bounceGain = (1.0f - juce::jlimit(0.0f, 1.0f, distance * 0.7f)) * erDamping;

            ssp_safety::ReadPosition read {};
            if (!ssp_safety::readPosition(delayWritePosition, dBufSize, delaySamples, read))
            { failClosed(buffer); return; }
            const int id1 = read.first, id2 = read.second;
            const float frac = read.fraction;

            float tapL = dDataL[id1] + frac * (dDataL[id2] - dDataL[id1]);
            float tapR = dDataR[id1] + frac * (dDataR[id2] - dDataR[id1]);

            // Reject invalid taps before they can contaminate recursive DSP.
            if (!ssp_safety::safeSample(tapL) || !ssp_safety::safeSample(tapR))
            { failClosed(buffer); return; }

            // Applicazione di erLevel al volume di uscita della riflessione
            earlyRefL += tapL * bounceGain * 0.25f * erLevel;
            earlyRefR += tapR * bounceGain * 0.25f * erLevel;
        }

        // Output al buffer principale
        buffer.setSample(0, sample, pannedL + earlyRefL);
        buffer.setSample(1, sample, pannedR + earlyRefR);

        // Avanziamo la testina e facciamo il loop se arriviamo alla fine
        delayWritePosition = (delayWritePosition + 1) % dBufSize;
    }

    if (!safeBlock(buffer)) { failClosed(buffer); return; }

    // 5. REVERBERO LATE
    juce::dsp::Reverb::Parameters revParams;
    float baseSize = 0.8f; float damping = 0.45f;
    if (themeChoice == 1) { baseSize = 0.65f; damping = 0.85f; }
    else if (themeChoice == 2) { baseSize = 0.9f; damping = 0.35f; }
    else if (themeChoice == 3) { baseSize = 0.98f; damping = 0.1f; }
    else if (themeChoice == 4) { baseSize = 0.5f; damping = 0.95f; }

    revParams.roomSize = juce::jlimit(0.0f, 1.0f, baseSize * sizeMultiplier);
    revParams.damping = damping;
    revParams.width = stereoWidth;

    revParams.dryLevel = sendMode ? 0.0f : (1.0f - (std::pow(currentZ, 0.8f) * 0.85f));
    revParams.wetLevel = std::pow(currentZ, 1.2f) * 0.85f;
    fxChain.template get<1>().setParameters(revParams);

    // 6. LOWPASS ATMOSFERICO
    float minCutoffZ = 16000.0f;
    if (themeChoice == 1) minCutoffZ = 9000.0f;
    else if (themeChoice == 2) minCutoffZ = 13000.0f;
    else if (themeChoice == 3) minCutoffZ = 18000.0f;
    else if (themeChoice == 4) minCutoffZ = 4500.0f;

    const auto cutoff = juce::jmap(currentZ, 0.0f, 1.0f, 20000.0f, minCutoffZ);
    fxChain.template get<0>().setCutoffFrequency(juce::jmin(cutoff, currentSampleRate * 0.499f));

    juce::dsp::AudioBlock<float> audioBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> context(audioBlock);
    // Preserve the original processing order; inspect between recursive stages.
    fxChain.template get<0>().process(context);
    if (!safeBlock(buffer)) { failClosed(buffer); return; }
    fxChain.template get<1>().process(context);
    if (!safeBlock(buffer)) { failClosed(buffer); return; }
    buffer.applyGain(juce::Decibels::decibelsToGain(outGainDB));
    const float degrees=parameter(rotateIndex), spread=parameter(spreadIndex);
    if (!ssp_safety::inRange(degrees,-45.f,45.f) || !ssp_safety::inRange(spread,0.f,1.f))
    { failClosed(buffer,false); return; }
    legacyMotion.target(degrees,spread);
    auto* ml=buffer.getWritePointer(0);
    auto* mr=buffer.getWritePointer(1);
    for(int i=0;i<buffer.getNumSamples();++i) legacyMotion.process(ml[i],mr[i]);
    // Critical: check BEFORE the limiter. SSE clipping can turn NaN into +1.
    if (!safeBlock(buffer)) { failClosed(buffer); return; }
    safetyLimiter.process(context);
    if (!safeBlock(buffer, 1.0f)) { failClosed(buffer); return; }
    applyRecoveryFade(buffer);
    faultLatched = false;

    updateMeters(buffer);
}

void GettoneSpacePannerProcessor::updateMeters(const juce::AudioBuffer<float>& buffer) noexcept
{
    peakL.store(buffer.getMagnitude(0, 0, buffer.getNumSamples()));
    peakR.store(buffer.getMagnitude(1, 0, buffer.getNumSamples()));

    int idx = scopeIndex.load(std::memory_order_relaxed);
    for (int sample = 0; sample < buffer.getNumSamples(); ++sample) {
        scopeL[(size_t) idx].store(buffer.getSample(0, sample), std::memory_order_relaxed);
        scopeR[(size_t) idx].store(buffer.getSample(1, sample), std::memory_order_relaxed);
        idx = (idx + 1) % 1024;
    }
    scopeIndex.store(idx, std::memory_order_release);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GettoneSpacePannerProcessor(); }
