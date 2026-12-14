#include "PadEdit.h"

#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <utility>

namespace ssp
{
using GroupInterface = Steinberg::Vst::IComponentHandler2;

void PadEditHost::setIComponentHandler(Steinberg::FUnknown* componentHandler)
{
    GroupHandler next;
    void* groupInterface = nullptr;
    if (componentHandler != nullptr
        && componentHandler->queryInterface(Steinberg::Vst::IComponentHandler2_iid, &groupInterface)
            == Steinberg::kResultOk
        && groupInterface != nullptr)
    {
        next.reset(static_cast<GroupInterface*>(groupInterface),
                   [](GroupInterface* handle) { handle->release(); });
    }

    // The old handle is released after unlocking. Host callbacks can re-enter JUCE.
    const juce::ScopedLock guard(lock);
    handler.swap(next);
}

PadEditHost::GroupHandler PadEditHost::startGroup()
{
    GroupHandler current;
    {
        const juce::ScopedLock guard(lock);
        current = handler;
    }

    if (current != nullptr && current->startGroupEdit() == Steinberg::kResultOk)
        return current;

    return {};
}

namespace
{
class GroupScope
{
public:
    explicit GroupScope(PadEditHost& host) : handler(host.startGroup()) {}
    ~GroupScope() { if (handler != nullptr) handler->finishGroupEdit(); }

private:
    PadEditHost::GroupHandler handler;
};
}

void PadEdit::select(juce::RangedAudioParameter& x, juce::RangedAudioParameter& y, PadPreview* audition)
{
    finish();
    xParameter = &x;
    yParameter = &y;
    if (audition != nullptr && !audition->transportPlaying.load(std::memory_order_relaxed))
        preview = audition;
}

void PadEdit::openGestures()
{
    xParameter->beginChangeGesture();
    yParameter->beginChangeGesture();
    started = true;
}

void PadEdit::sendValues(float normalX, float normalY)
{
    if (xParameter->getValue() != normalX)
        xParameter->setValueNotifyingHost(normalX);
    if (yParameter->getValue() != normalY)
        yParameter->setValueNotifyingHost(normalY);
}

void PadEdit::closeGestures()
{
    yParameter->endChangeGesture();
    xParameter->endChangeGesture();
    started = false;
}

void PadEdit::move(float x, float y)
{
    if (xParameter == nullptr)
        return;

    if (preview != nullptr && !preview->transportPlaying.load(std::memory_order_relaxed))
    {
        preview->set({ x, y });
        return;
    }

    const auto normalX = xParameter->convertTo0to1(x);
    const auto normalY = yParameter->convertTo0to1(y);
    if (xParameter->getValue() != normalX || yParameter->getValue() != normalY)
    {
        if (!started)
        {
            const GroupScope group(host);
            openGestures();
        }

        // Pair changes at each event so an automation pass retains its timestamps.
        const GroupScope group(host);
        sendValues(normalX, normalY);
    }

    if (preview != nullptr)
        std::exchange(preview, nullptr)->clear();
}

void PadEdit::finish()
{
    if (preview != nullptr)
    {
        if (const auto position = preview->get())
        {
            const auto normalX = xParameter->convertTo0to1(position->x);
            const auto normalY = yParameter->convertTo0to1(position->y);
            if (xParameter->getValue() != normalX || yParameter->getValue() != normalY)
            {
                const GroupScope group(host);
                openGestures();
                sendValues(normalX, normalY);
                closeGestures();
            }
        }
        std::exchange(preview, nullptr)->clear();
    }

    if (started)
    {
        const GroupScope group(host);
        closeGestures();
    }

    xParameter = nullptr;
    yParameter = nullptr;
}
}
