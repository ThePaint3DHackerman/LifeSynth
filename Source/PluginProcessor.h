#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LifeGrid.h"
#include "LifeSynthDSP.h"
#include <array>
#include <atomic>
#include <mutex>

class LifeSynthAudioProcessor : public juce::AudioProcessor {
public:
    LifeSynthAudioProcessor();
    ~LifeSynthAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LifeSynth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.25; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // UI -> Engine actions (thread-safe)
    void setCellFromUI(int x, int y, bool alive);
    void stepGenerationFromUI();
    void clearGridFromUI();
    void randomizeGridFromUI();
    void loadPatternFromUI(int patternIndex);

    // Lock-free UI telemetry
    std::array<uint16_t, lifesynth::DISP_H> getGridSnapshot() const noexcept;
    int getCurrentStep() const noexcept { return currentStep.load(std::memory_order_relaxed); }
    int getPopulation() const noexcept { return uiPopulation.load(std::memory_order_relaxed); }
    int getGeneration() const noexcept { return uiGeneration.load(std::memory_order_relaxed); }
    double getCurrentBpm() const noexcept { return currentBpm.load(std::memory_order_relaxed); }
    bool isPreviewPlaying() const noexcept { return previewPlaying.load(std::memory_order_relaxed); }
    void setPreviewPlaying(bool shouldPlay) noexcept { previewPlaying.store(shouldPlay, std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void publishGridSnapshotLocked() noexcept;

    lifesynth::LifeEngine life;
    lifesynth::PolyVoiceEngine synth;
    mutable std::mutex gridMutex;

    std::array<std::atomic<uint16_t>, lifesynth::DISP_H> uiGridRows {};
    std::atomic<int> currentStep { 0 };
    std::atomic<int> uiPopulation { 0 };
    std::atomic<int> uiGeneration { 0 };
    std::atomic<double> currentBpm { 130.0 };
    std::atomic<bool> previewPlaying { true };

    double hostSampleRate = 44100.0;
    double internalStepPhase = 0.0;
    int lastTriggeredStep = -1;
    int stepsSinceEvolve = 0;

    // MIDI state
    std::array<bool, 128> heldNotes {};
    int heldNoteCount = 0;
    int midiTranspose = 0;
    float gateSmoothed = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LifeSynthAudioProcessor)
};
