#include "../../../macos/Source/PluginProcessor.h"

#include <iostream>

namespace
{
juce::TextButton* findButton(juce::Component& parent, const juce::String& text)
{
    if (auto* button = dynamic_cast<juce::TextButton*>(&parent))
        if (button->getButtonText().startsWith(text))
            return button;
    for (auto* child : parent.getChildren())
        if (auto* button = findButton(*child, text))
            return button;
    return nullptr;
}

bool capture(juce::Component& component, const juce::File& destination)
{
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 1.5f);
    juce::FileOutputStream stream(destination);
    return stream.openedOk() && juce::PNGImageFormat{}.writeImageToStream(image, stream);
}
}

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    juce::ScopedJuceInitialiser_GUI gui;
    GettoneSpacePannerProcessor processor;
    if (juce::String(argv[1]) == "--shutdown")
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* badge = findButton(*editor, "v" JucePlugin_VersionString "-rc1");
        if (!badge)
            return 10;
        badge->onClick();
        auto* manual = findButton(*editor, "Check for updates");
        if (!manual)
            return 11;
        manual->onClick();
        std::cin.get();
        editor.reset();
        return 0;
    }
    const auto output = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    if (output.createDirectory().failed())
        return 3;

    for (int i = 0; i < 50; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* badge = findButton(*editor, "v" JucePlugin_VersionString "-rc1");
        if (!badge)
            return 4;
        if (i == 49)
        {
            if (!capture(*editor, output.getChildFile("SSP_1.2.0_Alpha_Version.png")))
                return 5;
            badge->onClick();
            auto* close = findButton(*editor, "Close");
            auto* manual = findButton(*editor, "Check for updates");
            auto* download = findButton(*editor, "Download Update");
            if (!close || !close->isVisible() || !manual || !manual->isVisible()
                || !download || !download->isVisible())
                return 6;
            if (!capture(*editor, output.getChildFile("SSP_1.2.0_Alpha_UpdatePanel.png")))
                return 7;
            close->onClick();
            if (close->isVisible())
                return 8;
            editor->setSize(500, 400);
            badge->onClick();
            if (!capture(*editor, output.getChildFile("SSP_1.2.0_Alpha_UpdatePanel_Small.png")))
                return 9;
        }
    }
    std::cout << "PASS 50 actual editors opened and destroyed; fixture UI shown, closed and resized\n";
}
