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

bool isManualButtonInHeader(juce::Component& editor, const juce::TextButton& help)
{
    const auto* save = findButton(editor, "SAVE");
    if (save == nullptr || !help.isVisible() || help.getTitle() != "User manual")
        return false;

    const auto bounds = help.getBounds();
    return editor.getLocalBounds().contains(bounds)
        && bounds.getX() >= save->getRight()
        && bounds.getY() == save->getY();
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
    if (juce::String(argv[1]) == "--open-manual")
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* button = findButton(*editor, "?");
        if (!button || !isManualButtonInHeader(*editor, *button)) return 14;
        button->onClick();
        return 0;
    }
    if (juce::String(argv[1]) == "--shutdown")
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* badge = findButton(*editor, "v" JucePlugin_VersionString "-rc7");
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
        auto* badge = findButton(*editor, "v" JucePlugin_VersionString "-rc7");
        if (!badge)
            return 4;
        if (i == 49)
        {
            if (!capture(*editor, output.getChildFile("RC7_Editor.png")))
                return 5;
            auto* adv = findButton(*editor, "ADV");
            auto* help = findButton(*editor, "?");
            if (!adv || !help || !isManualButtonInHeader(*editor, *help)) return 12;
            adv->onClick();
            if (!isManualButtonInHeader(*editor, *help)) return 17;
            for(auto* child:editor->getChildren()) {
                if(auto* slider=dynamic_cast<juce::Slider*>(child)) {
                    if(slider->getName()=="Rotation") slider->setValue(27,juce::sendNotificationSync);
                    if(slider->getName()=="Spread") slider->setValue(.45,juce::sendNotificationSync);
                }
            }
            if(std::abs(processor.treeState.getRawParameterValue("rotation")->load()-27.f)>.001f ||
               std::abs(processor.treeState.getRawParameterValue("spread")->load()-.45f)>.001f) return 16;
            if (!capture(*editor, output.getChildFile("RC7_ADV.png"))) return 13;
            adv->onClick();
            badge->onClick();
            auto* close = findButton(*editor, "Close");
            auto* manual = findButton(*editor, "Check for updates");
            auto* download = findButton(*editor, "Download Update");
            if (!close || !close->isVisible() || !manual || !manual->isVisible()
                || !download)
                return 6;
            if (!capture(*editor, output.getChildFile("RC7_UpdatePanel.png")))
                return 7;
            close->onClick();
            if (close->isVisible())
                return 8;
            editor->setSize(500, 400);
            if (!isManualButtonInHeader(*editor, *help)) return 18;
            if (!capture(*editor, output.getChildFile("RC7_Editor_Small.png"))) return 19;
            badge->onClick();
            if (!capture(*editor, output.getChildFile("RC7_UpdatePanel_Small.png")))
                return 9;
        }
    }
    std::cout << "PASS 50 actual editors opened and destroyed; manual button found in the header across ADV and editor sizes\n";
}
