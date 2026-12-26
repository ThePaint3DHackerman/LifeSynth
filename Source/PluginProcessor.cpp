#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

LifeSynthAudioProcessor::LifeSynthAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    std::lock_guard<std::mutex> lock(gridMutex);
    publishGridSnapshotLocked();
}

juce::AudioProcessorValueTreeState::ParameterLayout LifeSynthAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("rate", 1), "Rate",
        juce::StringArray{ "1/4", "1/8", "1/16", "1/32" }, 2));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("evolve", 1), "Evolve",
        juce::StringArray{ "Manual", "Every Step", "Every 4 Steps", "Every Bar", "Every 2 Bars" }, 3));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("waveform", 1), "Waveform",
        juce::StringArray{ "Saw", "Square", "Triangle", "Sine" }, 0));

    juce::StringArray scaleNames;
    for (int i = 0; i < lifesynth::kNumScales; ++i)
        scaleNames.add(lifesynth::kScales[i].name);

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("scale", 1), "Scale", scaleNames, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("root", 1), "Root",
        juce::StringArray{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID("octave", 1), "Octave", 2, 5, 3));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("attack", 1), "Attack",
        juce::NormalisableRange<float>(1.0f, 150.0f, 0.1f, 0.4f), 6.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("decay", 1), "Decay",
        juce::NormalisableRange<float>(30.0f, 1200.0f, 1.0f, 0.4f), 260.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("cutoff", 1), "Cutoff",
        juce::NormalisableRange<float>(150.0f, 14000.0f, 1.0f, 0.35f), 2800.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("resonance", 1), "Resonance",
        juce::NormalisableRange<float>(0.0f, 0.92f, 0.01f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("popMod", 1), "Pop to Cutoff",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("detune", 1), "Detune",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.18f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("gain", 1), "Gain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.72f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("midiGate", 1), "MIDI Gate", false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("autoReseed", 1), "Auto Reseed", true));

    return { params.begin(), params.end() };
}

void LifeSynthAudioProcessor::prepareToPlay(double sampleRate, int)
{
    hostSampleRate = sampleRate > 8000.0 ? sampleRate : 44100.0;
    synth.prepare(hostSampleRate);
    heldNotes.fill(false);
    heldNoteCount = 0;
    midiTranspose = 0;
    lastTriggeredStep = -1;
    stepsSinceEvolve = 0;
}

void LifeSynthAudioProcessor::releaseResources()
{
    synth.reset();
}

bool LifeSynthAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void LifeSynthAudioProcessor::publishGridSnapshotLocked() noexcept
{
    const auto packed = life.packRows();
    for (int y = 0; y < lifesynth::DISP_H; ++y)
        uiGridRows[static_cast<size_t>(y)].store(packed[static_cast<size_t>(y)], std::memory_order_relaxed);
    uiPopulation.store(life.population, std::memory_order_relaxed);
    uiGeneration.store(life.generation, std::memory_order_relaxed);
}

std::array<uint16_t, lifesynth::DISP_H> LifeSynthAudioProcessor::getGridSnapshot() const noexcept
{
    std::array<uint16_t, lifesynth::DISP_H> out {};
    for (int y = 0; y < lifesynth::DISP_H; ++y)
        out[static_cast<size_t>(y)] = uiGridRows[static_cast<size_t>(y)].load(std::memory_order_relaxed);
    return out;
}

void LifeSynthAudioProcessor::setCellFromUI(int x, int y, bool alive)
{
    std::lock_guard<std::mutex> lock(gridMutex);
    life.setCell(x, y, alive);
    publishGridSnapshotLocked();
}

void LifeSynthAudioProcessor::stepGenerationFromUI()
{
    std::lock_guard<std::mutex> lock(gridMutex);
    life.step();
    publishGridSnapshotLocked();
}

void LifeSynthAudioProcessor::clearGridFromUI()
{
    std::lock_guard<std::mutex> lock(gridMutex);
    life.clear();
    publishGridSnapshotLocked();
}

void LifeSynthAudioProcessor::randomizeGridFromUI()
{
    std::lock_guard<std::mutex> lock(gridMutex);
    life.randomize(0.28f);
    publishGridSnapshotLocked();
}

void LifeSynthAudioProcessor::loadPatternFromUI(int patternIndex)
{
    std::lock_guard<std::mutex> lock(gridMutex);
    life.loadPattern(patternIndex);
    publishGridSnapshotLocked();
}

void LifeSynthAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    // Handle incoming MIDI (Piano Roll note gate + live transpose relative to C4 = 60)
    for (const auto metadata : midiMessages) {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn()) {
            const int note = std::clamp(msg.getNoteNumber(), 0, 127);
            if (!heldNotes[static_cast<size_t>(note)]) {
                heldNotes[static_cast<size_t>(note)] = true;
                ++heldNoteCount;
            }
            midiTranspose = note - 60;
        } else if (msg.isNoteOff()) {
            const int note = std::clamp(msg.getNoteNumber(), 0, 127);
            if (heldNotes[static_cast<size_t>(note)]) {
                heldNotes[static_cast<size_t>(note)] = false;
                heldNoteCount = std::max(0, heldNoteCount - 1);
            }
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            heldNotes.fill(false);
            heldNoteCount = 0;
        }
    }

    // Read parameters
    const int rateIdx     = static_cast<int>(apvts.getRawParameterValue("rate")->load());
    const int evolveIdx   = static_cast<int>(apvts.getRawParameterValue("evolve")->load());
    const bool midiGateOn = apvts.getRawParameterValue("midiGate")->load() > 0.5f;
    const bool autoReseed = apvts.getRawParameterValue("autoReseed")->load() > 0.5f;

    lifesynth::SynthParams sp;
    sp.waveform      = static_cast<lifesynth::Waveform>(static_cast<int>(apvts.getRawParameterValue("waveform")->load()));
    sp.scaleIndex    = static_cast<int>(apvts.getRawParameterValue("scale")->load());
    sp.rootNote      = static_cast<int>(apvts.getRawParameterValue("root")->load());
    sp.baseOctave    = static_cast<int>(apvts.getRawParameterValue("octave")->load());
    sp.midiTranspose = midiTranspose;
    sp.attackMs      = apvts.getRawParameterValue("attack")->load();
    sp.decayMs       = apvts.getRawParameterValue("decay")->load();
    sp.cutoffHz      = apvts.getRawParameterValue("cutoff")->load();
    sp.resonance     = apvts.getRawParameterValue("resonance")->load();
    sp.popMod        = apvts.getRawParameterValue("popMod")->load();
    sp.detune        = apvts.getRawParameterValue("detune")->load();
    sp.gain          = apvts.getRawParameterValue("gain")->load();

    // Steps per quarter note: 1/4 -> 1, 1/8 -> 2, 1/16 -> 4, 1/32 -> 8
    static constexpr double kStepsPerBeat[4] = { 1.0, 2.0, 4.0, 8.0 };
    const double stepsPerBeat = kStepsPerBeat[std::clamp(rateIdx, 0, 3)];

    // Evolve interval in steps (0 = manual)
    static constexpr int kEvolveSteps[5] = { 0, 1, 4, lifesynth::DISP_W, lifesynth::DISP_W * 2 };
    const int evolveEvery = kEvolveSteps[std::clamp(evolveIdx, 0, 4)];

    // Host transport info
    double bpm = currentBpm.load(std::memory_order_relaxed);
    bool hostPlaying = false;
    bool hasHostPpq = false;
    double hostPpq = 0.0;

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm()) {
                if (*b > 20.0 && *b < 400.0) {
                    bpm = *b;
                    currentBpm.store(bpm, std::memory_order_relaxed);
                }
            }
            hostPlaying = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) {
                hasHostPpq = true;
                hostPpq = *ppq;
            }
        }
    }

    const bool shouldAdvance = hostPlaying || previewPlaying.load(std::memory_order_relaxed) || (midiGateOn && heldNoteCount > 0);
    const float targetGate = (!midiGateOn || heldNoteCount > 0) ? 1.0f : 0.0f;

    const double beatsPerSample = (bpm / 60.0) / hostSampleRate;
    const double stepsPerSample = beatsPerSample * stepsPerBeat;

    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;

    std::unique_lock<std::mutex> lock(gridMutex, std::try_to_lock);
    const int popSnapshot = lock.owns_lock() ? life.population : uiPopulation.load(std::memory_order_relaxed);

    for (int i = 0; i < numSamples; ++i) {
        gateSmoothed += 0.004f * (targetGate - gateSmoothed);

        if (shouldAdvance) {
            int stepIndex = 0;
            if (hostPlaying && hasHostPpq) {
                const double ppqAtSample = hostPpq + static_cast<double>(i) * beatsPerSample;
                const long long totalSteps = static_cast<long long>(std::floor(ppqAtSample * stepsPerBeat));
                stepIndex = static_cast<int>(((totalSteps % lifesynth::DISP_W) + lifesynth::DISP_W) % lifesynth::DISP_W);
            } else {
                internalStepPhase += stepsPerSample;
                if (internalStepPhase >= static_cast<double>(lifesynth::DISP_W))
                    internalStepPhase -= static_cast<double>(lifesynth::DISP_W);
                stepIndex = std::clamp(static_cast<int>(internalStepPhase), 0, lifesynth::DISP_W - 1);
            }

            if (stepIndex != lastTriggeredStep) {
                lastTriggeredStep = stepIndex;
                currentStep.store(stepIndex, std::memory_order_relaxed);

                if (lock.owns_lock()) {
                    // Trigger alive cells in the current column
                    if (targetGate > 0.5f) {
                        synth.triggerColumn(life, stepIndex, sp);
                    }

                    // Evolve the Game of Life grid on schedule
                    if (evolveEvery > 0) {
                        ++stepsSinceEvolve;
                        if (stepsSinceEvolve >= evolveEvery) {
                            stepsSinceEvolve = 0;
                            life.step();
                            if (life.population == 0 && autoReseed) {
                                life.randomize(0.26f, static_cast<uint32_t>(life.generation * 2654435761u + 1337u));
                            }
                            publishGridSnapshotLocked();
                        }
                    }
                }
            }
        }

        float l = 0.0f, r = 0.0f;
        synth.processSample(sp, popSnapshot, gateSmoothed, l, r);
        outL[i] = l;
        if (outR != nullptr) outR[i] = r;
    }
}

juce::AudioProcessorEditor* LifeSynthAudioProcessor::createEditor()
{
    return new LifeSynthAudioProcessorEditor(*this);
}

void LifeSynthAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        std::lock_guard<std::mutex> lock(gridMutex);
        juce::String gridStr;
        gridStr.preallocateBytes(lifesynth::DISP_W * lifesynth::DISP_H);
        for (int y = 0; y < lifesynth::DISP_H; ++y)
            for (int x = 0; x < lifesynth::DISP_W; ++x)
                gridStr += life.grid[y][x];
        state.setProperty("lifeGrid", gridStr, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void LifeSynthAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        if (xml->hasTagName(apvts.state.getType())) {
            auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            const juce::String gridStr = tree.getProperty("lifeGrid").toString();
            if (gridStr.length() == lifesynth::DISP_W * lifesynth::DISP_H) {
                std::lock_guard<std::mutex> lock(gridMutex);
                int idx = 0;
                for (int y = 0; y < lifesynth::DISP_H; ++y)
                    for (int x = 0; x < lifesynth::DISP_W; ++x)
                        life.grid[y][x] = (gridStr[idx++] == lifesynth::ALIVE) ? lifesynth::ALIVE : lifesynth::DEAD;
                life.recountPopulation();
                publishGridSnapshotLocked();
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LifeSynthAudioProcessor();
}
