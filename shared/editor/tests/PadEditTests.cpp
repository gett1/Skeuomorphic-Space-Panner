#include "../../../macos/Source/PluginProcessor.h"
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
using EventLog = std::vector<std::string>;

class TestHost final : public Steinberg::Vst::IComponentHandler2
{
public:
    explicit TestHost(EventLog& log) : events(log) {}

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** object) override
    {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler2_iid))
        {
            *object = static_cast<IComponentHandler2*>(this);
            addRef();
            return Steinberg::kResultOk;
        }
        *object = nullptr;
        return Steinberg::kNoInterface;
    }

    Steinberg::uint32 PLUGIN_API addRef() override { return ++refs; }
    Steinberg::uint32 PLUGIN_API release() override { return --refs; }
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool) override { return Steinberg::kNotImplemented; }
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString) override { return Steinberg::kNotImplemented; }
    Steinberg::tresult PLUGIN_API startGroupEdit() override
    {
        events.emplace_back("group begin");
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API finishGroupEdit() override
    {
        events.emplace_back("group end");
        return Steinberg::kResultOk;
    }

    Steinberg::uint32 refs = 1;
    EventLog& events;
};

class ParameterEvents final : public juce::AudioProcessorParameter::Listener
{
public:
    ParameterEvents(juce::RangedAudioParameter& parameter, EventLog& log, const char* axis)
        : param(parameter), events(log), name(axis)
    {
        param.addListener(this);
    }

    ~ParameterEvents() override { param.removeListener(this); }

    void parameterValueChanged(int, float) override { events.push_back(name); }
    void parameterGestureChanged(int, bool starting) override
    {
        events.push_back(name + (starting ? " begin" : " end"));
    }

private:
    juce::RangedAudioParameter& param;
    EventLog& events;
    std::string name;
};

void require(bool success, const char* scenario)
{
    std::cout << (success ? "PASS " : "FAIL ") << scenario << '\n';
    if (!success)
        std::exit(EXIT_FAILURE);
}
}

int main()
{
    EventLog events;
    TestHost host(events);
    GettoneSpacePannerProcessor processor;
    processor.padEditHost.setIComponentHandler(&host);
    auto& x = *processor.treeState.getParameter("posX");
    auto& y = *processor.treeState.getParameter("posY");
    ParameterEvents listenX(x, events, "x"), listenY(y, events, "y");

    ssp::PadEdit drag(processor.padEditHost);
    drag.select(x, y);
    drag.move(0.0f, 0.0f);
    drag.finish();
    require(events.empty(), "unchanged click opens no host gesture");

    drag.select(x, y);
    drag.move(0.25f, 0.25f);
    drag.move(0.45f, 0.15f);
    drag.move(0.45f, 0.15f);
    drag.finish();
    require(events == EventLog { "group begin", "x begin", "y begin", "group end",
                                 "group begin", "x", "y", "group end",
                                 "group begin", "x", "y", "group end",
                                 "group begin", "y end", "x end", "group end" },
            "diagonal drag uses continuous gestures and groups X and Y at each timestamp");

    events.clear();
    auto& preview = processor.padPreview;
    preview.transportPlaying.store(false);
    const auto beforeX = x.getValue(), beforeY = y.getValue();
    drag.select(x, y, &preview);
    drag.move(-0.25f, -0.5f);
    drag.move(-0.5f, -0.25f);
    const auto audible = processor.getPadPosition();
    require(events.empty() && x.getValue() == beforeX && y.getValue() == beforeY
            && audible.x == -0.5f && audible.y == -0.25f,
            "stopped drag auditions both coordinates without writing host parameters");
    drag.finish();
    require(events == EventLog { "group begin", "x begin", "y begin", "x", "y",
                                 "y end", "x end", "group end" }
                && !preview.get() && x.getValue() == x.convertTo0to1(-0.5f)
                && y.getValue() == y.convertTo0to1(-0.25f),
            "stopped drag sends only the final pair inside one host edit group");

    events.clear();
    preview.transportPlaying.store(false);
    drag.select(x, y, &preview);
    drag.move(0.25f, 0.25f);
    preview.transportPlaying.store(true);
    drag.move(0.45f, 0.15f);
    drag.finish();
    require(events == EventLog { "group begin", "x begin", "y begin", "group end",
                                 "group begin", "x", "y", "group end",
                                 "group begin", "y end", "x end", "group end" } && !preview.get(),
            "a transport start switches the drag to live automation and clears preview");

    events.clear();
    {
        ssp::PadEdit closingEditor(processor.padEditHost);
        closingEditor.select(x, y);
        closingEditor.move(-0.25f, y.convertFrom0to1(y.getValue()));
        processor.padEditHost.setIComponentHandler(nullptr);
    }
    require(events == EventLog { "group begin", "x begin", "y begin", "group end",
                                 "group begin", "x", "group end", "y end", "x end" } && host.refs == 1,
            "closing an editor completes parameter gestures after host detachment");

    events.clear();
    drag.select(x, y);
    drag.move(-0.5f, -0.5f);
    drag.finish();
    require(events == EventLog { "x begin", "y begin", "x", "y", "y end", "x end" },
            "host without group support gets one continuous edit on each axis");
}
