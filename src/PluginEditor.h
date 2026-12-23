#pragma once
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/Widgets.h"

class ThickrEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ThickrEditor (ThickrProcessor&);
    ~ThickrEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kBaseW = 1000, kBaseH = 700;

private:
    void timerCallback() override;
    void layoutContent();
    void refreshPresetList();
    void loadPresetFromCombo();
    void savePreset();
    void stepPreset (int delta);

    ThickrProcessor& proc;
    thickr::ui::ThickrLookAndFeel lnf;

    struct Content : juce::Component
    {
        void paint (juce::Graphics&) override;
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> sections;
    } content;

    // Cabecera
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" };
    juce::Label cpuLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userPresets;
    int lastProgram = -1;
    int snapshotTicks = 0;
    bool snapshotDone = false;

    std::vector<std::unique_ptr<thickr::ui::Knob>>   knobs;
    std::vector<std::unique_ptr<thickr::ui::Choice>> choices;
    std::vector<std::unique_ptr<thickr::ui::Toggle>> toggles;
    std::vector<std::unique_ptr<thickr::ui::ModRow>> modRows;

    thickr::ui::VoiceDisplay voiceDisplay;
    thickr::ui::LevelBars    levelBars;
    thickr::ui::SpectrumView spectrum;
    thickr::ui::CorrelationBar corrBar;
    thickr::ui::ModLed lfoLed[2], envLed;

    juce::Label subLabels[3];
    juce::TooltipWindow tooltips { this, 700 };
    std::map<juce::String, juce::Component*> byId;
    thickr::ui::Knob*   knob   (const juce::String& id, const juce::String& label);
    thickr::ui::Choice* choice (const juce::String& id, const juce::String& label);
    thickr::ui::Toggle* toggle (const juce::String& id, const juce::String& label);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThickrEditor)
};
