#include "PluginEditor.h"
#include <cmath>

// ==================== LifeGridComponent ====================

bool LifeGridComponent::hitTestCell(juce::Point<int> pt, int& outX, int& outY) const
{
    const auto gridArea = getLocalBounds().withTrimmedLeft(kLabelWidth).reduced(4);
    if (!gridArea.contains(pt)) return false;

    const float cellW = static_cast<float>(gridArea.getWidth()) / static_cast<float>(lifesynth::DISP_W);
    const float cellH = static_cast<float>(gridArea.getHeight()) / static_cast<float>(lifesynth::DISP_H);
    outX = std::clamp(static_cast<int>((pt.x - gridArea.getX()) / cellW), 0, lifesynth::DISP_W - 1);
    outY = std::clamp(static_cast<int>((pt.y - gridArea.getY()) / cellH), 0, lifesynth::DISP_H - 1);
    return true;
}

juce::String LifeGridComponent::getRowNoteName(int rowFromTop) const
{
    static constexpr const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int scaleIdx = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("scale")->load()), 0, lifesynth::kNumScales - 1);
    const int rootNote = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("root")->load()), 0, 11);
    const int baseOct  = static_cast<int>(processor.apvts.getRawParameterValue("octave")->load());

    const auto& scale = lifesynth::kScales[scaleIdx];
    const int degree = (lifesynth::DISP_H - 1) - rowFromTop;
    const int semi = rootNote + (degree / scale.length) * 12 + scale.intervals[degree % scale.length];
    const int noteIdx = ((semi % 12) + 12) % 12;
    const int oct = baseOct + (semi / 12);
    return juce::String(kNoteNames[noteIdx]) + juce::String(oct);
}

void LifeGridComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    g.setColour(theme.gridBg);
    g.fillRoundedRectangle(bounds.toFloat(), 8.0f);
    g.setColour(theme.border);
    g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f), 8.0f, 1.0f);

    const auto gridArea = bounds.withTrimmedLeft(kLabelWidth).reduced(4);
    const float cellW = static_cast<float>(gridArea.getWidth()) / static_cast<float>(lifesynth::DISP_W);
    const float cellH = static_cast<float>(gridArea.getHeight()) / static_cast<float>(lifesynth::DISP_H);

    const auto rows = processor.getGridSnapshot();
    const int playCol = processor.getCurrentStep();

    // Active playhead column highlight
    const juce::Rectangle<float> colRect(
        gridArea.getX() + playCol * cellW,
        static_cast<float>(gridArea.getY()),
        cellW,
        static_cast<float>(gridArea.getHeight()));
    g.setColour(theme.playheadCol);
    g.fillRoundedRectangle(colRect, 4.0f);

    // Draw note labels + 16x12 cells
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    for (int y = 0; y < lifesynth::DISP_H; ++y) {
        const float cy = gridArea.getY() + y * cellH;

        g.setColour(theme.textMuted);
        g.drawText(getRowNoteName(y),
                   juce::Rectangle<float>(4.0f, cy, static_cast<float>(kLabelWidth - 6), cellH),
                   juce::Justification::centredRight, false);

        const uint16_t mask = rows[static_cast<size_t>(y)];
        for (int x = 0; x < lifesynth::DISP_W; ++x) {
            const bool alive = (mask & (1u << x)) != 0;
            const bool onPlayhead = (x == playCol);
            const juce::Rectangle<float> r(
                gridArea.getX() + x * cellW + 2.0f,
                cy + 2.0f,
                cellW - 4.0f,
                cellH - 4.0f);

            if (alive) {
                g.setColour(onPlayhead ? theme.cellAliveActive : theme.cellAlive);
                g.fillRoundedRectangle(r, 4.0f);
            } else {
                // Subtle beat shading every 4 steps
                auto deadCol = theme.cellDead;
                if ((x / 4) % 2 == 1)
                    deadCol = theme.dark ? deadCol.brighter(0.06f) : deadCol.darker(0.04f);
                g.setColour(deadCol);
                g.fillRoundedRectangle(r, 3.0f);
            }
        }
    }
}

void LifeGridComponent::mouseDown(const juce::MouseEvent& e)
{
    int x = 0, y = 0;
    if (!hitTestCell(e.getPosition(), x, y)) return;

    const auto rows = processor.getGridSnapshot();
    const bool currentlyAlive = (rows[static_cast<size_t>(y)] & (1u << x)) != 0;
    paintValue = e.mods.isRightButtonDown() ? false : !currentlyAlive;
    lastDragX = x;
    lastDragY = y;
    processor.setCellFromUI(x, y, paintValue);
    repaint();
}

void LifeGridComponent::mouseDrag(const juce::MouseEvent& e)
{
    int x = 0, y = 0;
    if (!hitTestCell(e.getPosition(), x, y)) return;
    if (x == lastDragX && y == lastDragY) return;
    lastDragX = x;
    lastDragY = y;
    processor.setCellFromUI(x, y, paintValue);
    repaint();
}

// ==================== LifeSynthAudioProcessorEditor ====================

LifeSynthAudioProcessorEditor::LifeSynthAudioProcessorEditor(LifeSynthAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p), gridComponent(p)
{
    setSize(820, 520);
    setResizable(true, true);
    setResizeLimits(700, 460, 1280, 820);

    // Top bar
    titleLabel.setText("LifeSynth  |  by Lin.iF", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold)));
    addAndMakeVisible(titleLabel);

    statsLabel.setText("GEN 0  |  POP 0  |  130 BPM", juce::dontSendNotification);
    statsLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    statsLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(statsLabel);

    playButton.setClickingTogglesState(true);
    playButton.setToggleState(processor.isPreviewPlaying(), juce::dontSendNotification);
    playButton.onClick = [this] {
        processor.setPreviewPlaying(playButton.getToggleState());
    };
    addAndMakeVisible(playButton);

    stepButton.onClick = [this] { processor.stepGenerationFromUI(); };
    addAndMakeVisible(stepButton);

    randButton.onClick = [this] { processor.randomizeGridFromUI(); };
    addAndMakeVisible(randButton);

    clearButton.onClick = [this] { processor.clearGridFromUI(); };
    addAndMakeVisible(clearButton);

    patternBox.addItemList({
        "Glider + Blinker",
        "R-Pentomino",
        "Spaceship (LWSS)",
        "Toads & Beacons",
        "Pentadecathlon",
        "Acorn"
    }, 1);
    patternBox.setSelectedId(1, juce::dontSendNotification);
    patternBox.onChange = [this] {
        const int idx = patternBox.getSelectedItemIndex();
        if (idx >= 0) processor.loadPatternFromUI(idx);
    };
    addAndMakeVisible(patternBox);

    themeButton.onClick = [this] { applyTheme(!theme.dark); };
    addAndMakeVisible(themeButton);

    addAndMakeVisible(gridComponent);

    // Helper for selector combo boxes
    auto setupCombo = [this](juce::ComboBox& box, juce::Label& lbl, const juce::String& name, const juce::String& paramId) {
        lbl.setText(name, juce::dontSendNotification);
        lbl.setFont(juce::Font(juce::FontOptions(11.0f)));
        addAndMakeVisible(lbl);

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor.apvts.getParameter(paramId))) {
            box.addItemList(choice->choices, 1);
        } else if (auto* intP = dynamic_cast<juce::AudioParameterInt*>(processor.apvts.getParameter(paramId))) {
            for (int v = intP->getRange().getStart(); v <= intP->getRange().getEnd(); ++v)
                box.addItem("Oct " + juce::String(v), v - intP->getRange().getStart() + 1);
        }
        addAndMakeVisible(box);
    };

    setupCombo(rateBox,   rateLabel,   "Rate",   "rate");
    setupCombo(evolveBox, evolveLabel, "Evolve", "evolve");
    setupCombo(waveBox,   waveLabel,   "Wave",   "waveform");
    setupCombo(scaleBox,  scaleLabel,  "Scale",  "scale");
    setupCombo(rootBox,   rootLabel,   "Root",   "root");
    setupCombo(octaveBox, octaveLabel, "Octave", "octave");

    rateAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "rate", rateBox);
    evolveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "evolve", evolveBox);
    waveAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "waveform", waveBox);
    scaleAtt  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "scale", scaleBox);
    rootAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "root", rootBox);
    octaveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "octave", octaveBox);

    addAndMakeVisible(midiGateBtn);
    addAndMakeVisible(autoReseedBtn);
    midiGateAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, "midiGate", midiGateBtn);
    autoReseedAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, "autoReseed", autoReseedBtn);

    // Slim horizontal sliders with right-click FL Studio parameter automation
    struct KnobSpec { const char* id; const char* title; const char* suffix; };
    const KnobSpec specs[] = {
        { "attack",    "Attack",   " ms" },
        { "decay",     "Decay",    " ms" },
        { "cutoff",    "Cutoff",   " Hz" },
        { "resonance", "Reso",     "" },
        { "popMod",    "Pop->Cut", "" },
        { "detune",    "Detune",   "" },
        { "gain",      "Gain",     "" }
    };

    knobs.clear();
    knobs.reserve(sizeof(specs) / sizeof(specs[0]));
    for (size_t i = 0; i < sizeof(specs) / sizeof(specs[0]); ++i) {
        auto k = std::make_unique<ParamKnob>();
        auto* param = processor.apvts.getParameter(specs[i].id);
        k->slider = std::make_unique<AutomatableSlider>(*this, param);
        auto& s = *k->slider;
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 18);
        s.setTextValueSuffix(specs[i].suffix);
        addAndMakeVisible(s);

        k->label.setText(specs[i].title, juce::dontSendNotification);
        k->label.setFont(juce::Font(juce::FontOptions(11.0f)));
        addAndMakeVisible(k->label);

        k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor.apvts, specs[i].id, s);
        knobs.push_back(std::move(k));
    }

    applyTheme(true);
    startTimerHz(30);
}

void LifeSynthAudioProcessorEditor::applyTheme(bool dark)
{
    theme = LifeTheme::make(dark);
    themeButton.setButtonText(dark ? "Light" : "Dark");
    gridComponent.setTheme(theme);

    auto& lf = getLookAndFeel();
    lf.setColour(juce::ResizableWindow::backgroundColourId, theme.bg);
    lf.setColour(juce::Label::textColourId, theme.text);
    lf.setColour(juce::TextButton::buttonColourId, theme.panel);
    lf.setColour(juce::TextButton::buttonOnColourId, theme.accent);
    lf.setColour(juce::TextButton::textColourOffId, theme.text);
    lf.setColour(juce::TextButton::textColourOnId, dark ? juce::Colour(0xff0b120e) : juce::Colours::white);
    lf.setColour(juce::ComboBox::backgroundColourId, theme.panel);
    lf.setColour(juce::ComboBox::textColourId, theme.text);
    lf.setColour(juce::ComboBox::outlineColourId, theme.border);
    lf.setColour(juce::ComboBox::arrowColourId, theme.textMuted);
    lf.setColour(juce::PopupMenu::backgroundColourId, theme.panel);
    lf.setColour(juce::PopupMenu::textColourId, theme.text);
    lf.setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    lf.setColour(juce::PopupMenu::highlightedTextColourId, dark ? juce::Colour(0xff0b120e) : juce::Colours::white);
    lf.setColour(juce::ToggleButton::textColourId, theme.text);
    lf.setColour(juce::ToggleButton::tickColourId, theme.accent);
    lf.setColour(juce::ToggleButton::tickDisabledColourId, theme.textMuted);
    lf.setColour(juce::Slider::trackColourId, theme.accent);
    lf.setColour(juce::Slider::backgroundColourId, theme.border);
    lf.setColour(juce::Slider::thumbColourId, theme.text);
    lf.setColour(juce::Slider::textBoxTextColourId, theme.text);
    lf.setColour(juce::Slider::textBoxOutlineColourId, theme.border);
    lf.setColour(juce::Slider::textBoxBackgroundColourId, theme.panel);

    statsLabel.setColour(juce::Label::textColourId, theme.textMuted);
    repaint();
}

void LifeSynthAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(theme.bg);

    // Subtle bottom control panel container
    const auto bottomPanel = getLocalBounds().reduced(12).removeFromBottom(132);
    g.setColour(theme.panel);
    g.fillRoundedRectangle(bottomPanel.toFloat(), 8.0f);
    g.setColour(theme.border);
    g.drawRoundedRectangle(bottomPanel.toFloat().reduced(0.5f), 8.0f, 1.0f);
}

void LifeSynthAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(12);

    // Top bar
    auto topBar = area.removeFromTop(34);
    titleLabel.setBounds(topBar.removeFromLeft(185));
    statsLabel.setBounds(topBar.removeFromLeft(195));

    themeButton.setBounds(topBar.removeFromRight(58).reduced(2));
    patternBox.setBounds(topBar.removeFromRight(138).reduced(2));
    clearButton.setBounds(topBar.removeFromRight(56).reduced(2));
    randButton.setBounds(topBar.removeFromRight(64).reduced(2));
    stepButton.setBounds(topBar.removeFromRight(52).reduced(2));
    playButton.setBounds(topBar.removeFromRight(52).reduced(2));

    area.removeFromTop(8);

    // Bottom control panel
    auto bottomPanel = area.removeFromBottom(132).reduced(10, 8);
    area.removeFromBottom(8);

    // Main 16x12 Conway grid takes all remaining space
    gridComponent.setBounds(area);

    // Bottom row 1: selectors + toggles
    auto row1 = bottomPanel.removeFromTop(42);
    auto placeCombo = [&](juce::Label& lbl, juce::ComboBox& box, int w) {
        auto slot = row1.removeFromLeft(w).reduced(3, 0);
        lbl.setBounds(slot.removeFromTop(14));
        box.setBounds(slot);
    };

    placeCombo(rateLabel,   rateBox,   74);
    placeCombo(evolveLabel, evolveBox, 114);
    placeCombo(waveLabel,   waveBox,   84);
    placeCombo(scaleLabel,  scaleBox,  132);
    placeCombo(rootLabel,   rootBox,   64);
    placeCombo(octaveLabel, octaveBox, 74);

    auto toggleCol = row1.reduced(4, 0);
    midiGateBtn.setBounds(toggleCol.removeFromTop(20));
    autoReseedBtn.setBounds(toggleCol.removeFromTop(20));

    bottomPanel.removeFromTop(8);

    // Bottom row 2: 2 compact rows of slim sliders (4 on top, 3 on bottom)
    auto sliderRowA = bottomPanel.removeFromTop(30);
    bottomPanel.removeFromTop(4);
    auto sliderRowB = bottomPanel.removeFromTop(30);

    const int wA = sliderRowA.getWidth() / 4;
    for (size_t i = 0; i < 4 && i < knobs.size(); ++i) {
        auto slot = sliderRowA.removeFromLeft(wA).reduced(4, 2);
        knobs[i]->label.setBounds(slot.removeFromLeft(54));
        knobs[i]->slider->setBounds(slot);
    }

    const int wB = sliderRowB.getWidth() / 3;
    for (size_t i = 4; i < knobs.size(); ++i) {
        auto slot = sliderRowB.removeFromLeft(wB).reduced(4, 2);
        knobs[i]->label.setBounds(slot.removeFromLeft(62));
        knobs[i]->slider->setBounds(slot);
    }
}

void LifeSynthAudioProcessorEditor::timerCallback()
{
    statsLabel.setText(
        "GEN " + juce::String(processor.getGeneration()) +
        "  |  POP " + juce::String(processor.getPopulation()) +
        "  |  " + juce::String(static_cast<int>(std::round(processor.getCurrentBpm()))) + " BPM",
        juce::dontSendNotification);
    gridComponent.repaint();
}
