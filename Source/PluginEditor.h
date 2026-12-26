#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

struct LifeTheme {
    bool dark = true;
    juce::Colour bg;
    juce::Colour panel;
    juce::Colour gridBg;
    juce::Colour cellDead;
    juce::Colour cellAlive;
    juce::Colour cellAliveActive;
    juce::Colour playheadCol;
    juce::Colour border;
    juce::Colour text;
    juce::Colour textMuted;
    juce::Colour accent;

    static LifeTheme make(bool isDark) {
        LifeTheme t;
        t.dark = isDark;
        if (isDark) {
            t.bg              = juce::Colour(0xff12151b);
            t.panel           = juce::Colour(0xff191e27);
            t.gridBg          = juce::Colour(0xff0d1015);
            t.cellDead        = juce::Colour(0xff1b212c);
            t.cellAlive       = juce::Colour(0xff3ee08f);
            t.cellAliveActive = juce::Colour(0xffa9ffd2);
            t.playheadCol     = juce::Colour(0x283ee08f);
            t.border          = juce::Colour(0xff2a3240);
            t.text            = juce::Colour(0xffeef2f7);
            t.textMuted       = juce::Colour(0xff9aa5b6);
            t.accent          = juce::Colour(0xff3ee08f);
        } else {
            t.bg              = juce::Colour(0xfff1f3f7);
            t.panel           = juce::Colour(0xffffffff);
            t.gridBg          = juce::Colour(0xffe6eaf1);
            t.cellDead        = juce::Colour(0xfff7f9fc);
            t.cellAlive       = juce::Colour(0xff0c9658);
            t.cellAliveActive = juce::Colour(0xff07643a);
            t.playheadCol     = juce::Colour(0x260c9658);
            t.border          = juce::Colour(0xffc7cfdc);
            t.text            = juce::Colour(0xff101319);
            t.textMuted       = juce::Colour(0xff3a4252);
            t.accent          = juce::Colour(0xff0c9658);
        }
        return t;
    }
};

// Slider that supports FL Studio native right-click VST3 parameter automation menu
class AutomatableSlider : public juce::Slider {
public:
    AutomatableSlider(juce::AudioProcessorEditor& ownerEditor, juce::RangedAudioParameter* param)
        : editor(ownerEditor), parameter(param) {}

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isRightButtonDown() && parameter != nullptr) {
            if (auto* hostCtx = editor.getHostContext()) {
                if (auto menu = hostCtx->getContextMenuForParameter(parameter)) {
                    menu->showNativeMenu(e.getScreenPosition());
                    return;
                }
            }
        }
        juce::Slider::mouseDown(e);
    }

private:
    juce::AudioProcessorEditor& editor;
    juce::RangedAudioParameter* parameter = nullptr;
};

class LifeGridComponent : public juce::Component {
public:
    explicit LifeGridComponent(LifeSynthAudioProcessor& p) : processor(p) {}

    void setTheme(const LifeTheme& t) { theme = t; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

private:
    bool hitTestCell(juce::Point<int> pt, int& outX, int& outY) const;
    juce::String getRowNoteName(int rowFromTop) const;

    LifeSynthAudioProcessor& processor;
    LifeTheme theme = LifeTheme::make(true);
    bool paintValue = true;
    int lastDragX = -1;
    int lastDragY = -1;
    static constexpr int kLabelWidth = 36;
};

class LifeSynthAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer {
public:
    explicit LifeSynthAudioProcessorEditor(LifeSynthAudioProcessor&);
    ~LifeSynthAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyTheme(bool dark);

    LifeSynthAudioProcessor& processor;
    LifeTheme theme = LifeTheme::make(true);

    // Top bar
    juce::Label titleLabel;
    juce::Label statsLabel;
    juce::TextButton playButton { "Play" };
    juce::TextButton stepButton { "Step" };
    juce::TextButton randButton { "Random" };
    juce::TextButton clearButton { "Clear" };
    juce::ComboBox patternBox;
    juce::TextButton themeButton { "Light" };

    // Main interactive 16x12 Conway grid
    LifeGridComponent gridComponent;

    // Selectors
    juce::ComboBox rateBox, evolveBox, waveBox, scaleBox, rootBox, octaveBox;
    juce::Label rateLabel, evolveLabel, waveLabel, scaleLabel, rootLabel, octaveLabel;
    juce::ToggleButton midiGateBtn { "MIDI Gate" };
    juce::ToggleButton autoReseedBtn { "Auto-Reseed" };

    // Slim sliders with FL Studio right-click automation
    struct ParamKnob {
        std::unique_ptr<AutomatableSlider> slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    std::vector<std::unique_ptr<ParamKnob>> knobs;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rateAtt, evolveAtt, waveAtt, scaleAtt, rootAtt, octaveAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiGateAtt, autoReseedAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LifeSynthAudioProcessorEditor)
};
