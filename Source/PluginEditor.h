// Brave New Worlds - editor (the faceplate in the approved mockup)
#pragma once

#include "PluginProcessor.h"
#include "ui/Face.h"

class BraveNewWorldsEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BraveNewWorldsEditor (BraveNewWorldsProcessor&);
    ~BraveNewWorldsEditor() override;
    void paint (juce::Graphics&) override {}
    void resized() override {}
    static constexpr int kWidth = 1000, kHeight = 660;
    bool savePresetTo (const juce::File&);
    void say (const juce::String&);

    class Faceplate;
    Faceplate& getFaceplate() noexcept { return *face; }

private:
    void timerCallback() override;
    void applySize();
    void showMenu();
    void chooseAndSavePreset();
    void chooseAndLoadPreset();
    void chooseClip();
    void chooseAudioFolder();
    void showProblem (const juce::String& title, const juce::String& message);
    void refreshPresetLabel();

    BraveNewWorldsProcessor& proc;
    bnw::ui::FaceLookAndFeel lnf;
    std::unique_ptr<Faceplate> face;
    juce::TooltipWindow tooltips { this, 700 };
    std::unique_ptr<juce::FileChooser> fileChooser;
    int savedFlashTicks = 0, seenRevision = -1;
    bool toldAsleep = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BraveNewWorldsEditor)
};
