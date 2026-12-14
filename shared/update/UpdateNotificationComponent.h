#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "UpdateChecker.h"

namespace gett1::updates
{
class UpdateNotificationComponent final : public juce::Component, private juce::Timer
{
public:
    UpdateNotificationComponent(juce::String installedVersion, juce::Typeface::Ptr,
                                juce::Colour text, juce::Colour accent,
                                UpdateChecker* testChecker = nullptr);
    void place(const juce::AffineTransform&);

private:
    void resized() override;
    void paint(juce::Graphics&) override;
    void timerCallback() override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    void refresh();
    juce::Font font(float) const;

    UpdateChecker& checker;
    juce::String version;
    juce::Typeface::Ptr typeface;
    juce::Colour textColour, accentColour;
    juce::TextButton badge, check { "Check for updates" }, close { "Close" };
    juce::TextButton download { "Download Update" }, remind { "Remind Me Later" }, skip { "Skip This Version" };
    juce::ToggleButton automatic;
    juce::TextEditor notes;
    Snapshot current;
    std::optional<Manifest> rendered;
    int timerTicks = 0;
    bool isOpen = false;
    bool openingBrowserFailed = false;
};
}
