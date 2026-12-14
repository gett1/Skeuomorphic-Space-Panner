#include "UpdateNotificationComponent.h"

namespace gett1::updates
{
namespace
{
const juce::Colour plate(0xff242622);
const juce::Colour control(0xff383730);

juce::File settingsFile()
{
    auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    root = root.getChildFile("Application Support");
   #endif
    return root.getChildFile("gett1").getChildFile("Skeuomorphic Space Panner Free")
        .getChildFile("updates.json");
}

UpdateChecker& sharedChecker(const juce::String& installedVersion)
{
    static UpdateChecker checker(
        { "skeuomorphic-space-panner", "free", installedVersion.toStdString(),
          "https://raw.githubusercontent.com/gett1/Skeuomorphic-Space-Panner/main/update.json",
          "https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3" },
        { fetchHttps,
          [] {
              const auto file = settingsFile();
              if (file.getSize() > static_cast<juce::int64>(manifestLimit))
                  return std::string{};
              juce::FileInputStream stream(file);
              if (!stream.openedOk())
                  return std::string{};
              std::string bytes(manifestLimit + 1, '\0');
              const auto count = stream.read(bytes.data(), static_cast<int>(bytes.size()));
              bytes.resize(static_cast<size_t>(juce::jmax(0, count)));
              return bytes;
          },
          [](const std::string& data) {
              const auto file = settingsFile();
              return file.getParentDirectory().createDirectory().wasOk()
                  && file.replaceWithData(data.data(), data.size());
          } });
    return checker;
}

juce::String statusText(State state)
{
    switch (state)
    {
        case State::idle: return "Ready to check for updates.";
        case State::checking: return "Checking for updates...";
        case State::upToDate: return "You are using the latest version.";
        case State::available: return "A new version is available.";
        case State::offline: return "Network unavailable. Check your connection.";
        case State::connectionError: return "Unable to check for updates.";
        case State::invalidResponse: return "The update response was invalid.";
        case State::disabled: return "Automatic update checks are disabled.";
    }
    return {};
}
}

UpdateNotificationComponent::UpdateNotificationComponent(juce::String installedVersion,
    juce::Typeface::Ptr face, juce::Colour text, juce::Colour accent, UpdateChecker* testChecker)
    : checker(testChecker != nullptr ? *testChecker : sharedChecker(installedVersion)),
      version(std::move(installedVersion)), typeface(std::move(face)), textColour(text), accentColour(accent)
{
    for (auto* button : { &badge, &check, &close, &download, &remind, &skip })
    {
        addChildComponent(*button);
        button->setColour(juce::TextButton::buttonColourId, control);
        button->setColour(juce::TextButton::textColourOffId, textColour);
    }
    addChildComponent(automatic);
    automatic.setTitle("Automatically check for updates");
    automatic.setColour(juce::ToggleButton::textColourId, textColour);
    automatic.setColour(juce::ToggleButton::tickColourId, accentColour);
    addChildComponent(notes);
    notes.setMultiLine(true);
    notes.setReadOnly(true);
    notes.setColour(juce::TextEditor::backgroundColourId, plate.darker(0.25f));
    notes.setColour(juce::TextEditor::outlineColourId, textColour.withAlpha(0.2f));
    notes.setColour(juce::TextEditor::textColourId, textColour);
    notes.setTitle("Release notes");

    badge.onClick = [this] { isOpen = !isOpen; refresh(); };
    close.onClick = [this] { isOpen = false; refresh(); badge.grabKeyboardFocus(); };
    check.onClick = [this] { openingBrowserFailed = false; checker.checkManually(); refresh(); };
    automatic.onClick = [this] { checker.setAutomatic(automatic.getToggleState()); };
    download.onClick = [this] {
        if (current.update)
        {
            openingBrowserFailed = !juce::URL(juce::String(current.update->downloadUrl)).launchInDefaultBrowser();
            repaint();
        }
    };
    remind.onClick = [this] {
        if (current.update)
            checker.remindLater(current.update->version);
        isOpen = false;
        refresh();
    };
    skip.onClick = [this] {
        if (current.update)
            checker.skipVersion(current.update->version);
        isOpen = false;
        refresh();
    };

    setInterceptsMouseClicks(false, true);
    addAndMakeVisible(badge);
    refresh();
    startTimer(250);
}

void UpdateNotificationComponent::place(const juce::AffineTransform& transform)
{
    // Use the same logical coordinates as the existing editor.
    setBounds(105, 212, 465, 282);
    setTransform(transform);
}

juce::Font UpdateNotificationComponent::font(float size) const
{
    return juce::Font(juce::FontOptions(typeface).withHeight(size));
}

void UpdateNotificationComponent::resized()
{
    badge.setBounds(324, 264, 141, 18);
    close.setBounds(382, 12, 65, 20);
    check.setBounds(18, 83, 137, 21);
    automatic.setBounds(165, 83, 277, 21);
    notes.setBounds(18, 114, 429, 55);
    notes.applyFontToAllText(font(13.0f));
    download.setBounds(18, 180, 138, 22);
    remind.setBounds(165, 180, 138, 22);
    skip.setBounds(312, 180, 135, 22);
}

void UpdateNotificationComponent::paint(juce::Graphics& g)
{
    if (!isOpen)
        return;
    const auto panel = juce::Rectangle<float>(0, 0, 465, 264);
    g.setColour(plate);
    g.fillRoundedRectangle(panel, 5.0f);
    g.setColour(accentColour.withAlpha(0.65f));
    g.drawRoundedRectangle(panel.reduced(0.5f), 5.0f, 1.0f);
    g.setColour(textColour);
    g.setFont(font(18.0f));
    g.drawText("Plugin updates", 18, 10, 350, 24, juce::Justification::centredLeft);
    g.setFont(font(14.0f));
    const auto latest = current.update ? "   Latest v" + juce::String(current.update->version) : juce::String{};
    g.drawText("Installed v" + version + latest, 18, 35, 430, 20, juce::Justification::centredLeft);
    g.drawText(statusText(current.state), 18, 56, 430, 20, juce::Justification::centredLeft);

    g.setFont(font(13.0f));
    g.drawText("Automatically check for updates", 187, 83, 255, 21, juce::Justification::centredLeft);
    if (current.update)
    {
        const auto install = openingBrowserFailed ? "Unable to open the browser."
                                                   : "Close your DAW before installing the update.";
        g.drawText(install, 18, 208, 429, 18, juce::Justification::centredLeft);
    }
    g.drawText("Contacts GitHub only to check for updates. No usage data sent.",
               18, 230, 430, 17, juce::Justification::centredLeft);
    if (!current.settingsSaved)
        g.drawText("Update preferences could not be saved.", 18, 247, 429, 16, juce::Justification::centredLeft);
}

void UpdateNotificationComponent::timerCallback()
{
    if (timerTicks++ % 120 == 0)
        checker.checkAutomatically();
    refresh();
}

void UpdateNotificationComponent::refresh()
{
    current = checker.snapshot();
    setInterceptsMouseClicks(isOpen, true);
    badge.setButtonText("v" + version + (current.notify ? "  \xe2\x86\x91 Update available" : ""));
    badge.setColour(juce::TextButton::textColourOffId, current.notify ? accentColour : textColour);
    badge.setTitle(current.notify ? "Plugin version and available update" : "Plugin version and update settings");

    for (auto* controlComponent : { static_cast<juce::Component*>(&close),
            static_cast<juce::Component*>(&check), static_cast<juce::Component*>(&automatic) })
        controlComponent->setVisible(isOpen);
    const bool showUpdate = isOpen && current.update.has_value();
    for (auto* button : { &download, &remind, &skip })
        button->setVisible(showUpdate);
    notes.setVisible(showUpdate);
    check.setEnabled(current.ready && current.state != State::checking);
    automatic.setEnabled(current.ready);
    automatic.setToggleState(current.automatic, juce::dontSendNotification);

    if (showUpdate && (!rendered || rendered->version != current.update->version
                                  || rendered->notes != current.update->notes))
    {
        juce::StringArray lines;
        for (const auto& line : current.update->notes)
            lines.add(juce::String(line));
        notes.setFont(font(13.0f));
        notes.setText(lines.joinIntoString("\n"), false);
        rendered = current.update;
    }
    repaint();
}
}
