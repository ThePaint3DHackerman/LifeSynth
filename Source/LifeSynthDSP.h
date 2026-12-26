#pragma once

#include "LifeGrid.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace lifesynth {

enum class Waveform : int {
    Saw = 0,
    Square = 1,
    Triangle = 2,
    Sine = 3
};

struct ScaleDef {
    const char* name;
    int length;
    int intervals[12];
};

inline constexpr ScaleDef kScales[] = {
    { "Minor Pentatonic", 5,  { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },
    { "Major Pentatonic", 5,  { 0, 2, 4, 7, 9,  0, 0, 0, 0, 0, 0, 0 } },
    { "Natural Minor",    7,  { 0, 2, 3, 5, 7,  8, 10, 0, 0, 0, 0, 0 } },
    { "Major",            7,  { 0, 2, 4, 5, 7,  9, 11, 0, 0, 0, 0, 0 } },
    { "Dorian",           7,  { 0, 2, 3, 5, 7,  9, 10, 0, 0, 0, 0, 0 } },
    { "Phrygian",         7,  { 0, 1, 3, 5, 7,  8, 10, 0, 0, 0, 0, 0 } },
    { "Chromatic",        12, { 0, 1, 2, 3, 4,  5, 6, 7, 8, 9, 10, 11 } }
};

inline constexpr int kNumScales = static_cast<int>(sizeof(kScales) / sizeof(kScales[0]));

struct SynthParams {
    Waveform waveform = Waveform::Saw;
    int scaleIndex = 0;
    int rootNote = 0;       // 0 = C .. 11 = B
    int baseOctave = 3;     // 2..5
    int midiTranspose = 0;  // semitones from C4 (60)
    float attackMs = 6.0f;
    float decayMs = 260.0f;
    float cutoffHz = 2800.0f;
    float resonance = 0.25f;
    float popMod = 0.35f;   // population -> filter brightness modulation
    float detune = 0.18f;   // stereo detune spread
    float gain = 0.72f;
};

class PolyVoiceEngine {
public:
    void prepare(double sr) noexcept {
        sampleRate = sr > 8000.0 ? sr : 44100.0;
        reset();
    }

    void reset() noexcept {
        for (auto& v : voices) {
            v = Voice{};
        }
        lpL1 = lpL2 = lpR1 = lpR2 = 0.0f;
    }

    static float rowToFrequency(int rowFromTop, int scaleIndex, int rootNote, int baseOctave, int transposeSemi) noexcept {
        const int sIdx = std::clamp(scaleIndex, 0, kNumScales - 1);
        const auto& scale = kScales[sIdx];
        const int degree = (DISP_H - 1) - std::clamp(rowFromTop, 0, DISP_H - 1); // Bottom = lowest, top = highest
        const int octOffset = degree / scale.length;
        const int idxInScale = degree % scale.length;
        const int midiNote = (baseOctave + 1) * 12 + rootNote + octOffset * 12 + scale.intervals[idxInScale] + transposeSemi;
        return 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
    }

    void triggerColumn(const LifeEngine& life, int col, const SynthParams& p) noexcept {
        if (col < 0 || col >= DISP_W) return;
        for (int y = 0; y < DISP_H; ++y) {
            if (life.isAlive(col, y)) {
                auto& v = voices[static_cast<size_t>(y)];
                v.freq = rowToFrequency(y, p.scaleIndex, p.rootNote, p.baseOctave, p.midiTranspose);
                v.stage = Voice::Attack;
                v.active = true;
                // Spread voices slightly across stereo field by pitch
                v.pan = -0.55f + 1.10f * (static_cast<float>(y) / static_cast<float>(DISP_H - 1));
            }
        }
    }

    void processSample(const SynthParams& p, int population, float gateGain, float& outL, float& outR) noexcept {
        const float sr = static_cast<float>(sampleRate);
        const float atkRate = 1.0f / std::max(1.0f, (p.attackMs * 0.001f) * sr);
        const float decCoeff = std::exp(-1.0f / std::max(1.0f, (p.decayMs * 0.001f) * sr));
        const float detuneRatio = 1.0f + p.detune * 0.012f;

        float sumL = 0.0f;
        float sumR = 0.0f;

        for (auto& v : voices) {
            if (!v.active) continue;

            if (v.stage == Voice::Attack) {
                v.env += atkRate;
                if (v.env >= 1.0f) {
                    v.env = 1.0f;
                    v.stage = Voice::Decay;
                }
            } else {
                v.env *= decCoeff;
                if (v.env < 0.0004f) {
                    v.env = 0.0f;
                    v.active = false;
                    continue;
                }
            }

            const float inc1 = v.freq / sr;
            const float inc2 = (v.freq * detuneRatio) / sr;
            v.phase1 += inc1;
            if (v.phase1 >= 1.0f) v.phase1 -= 1.0f;
            v.phase2 += inc2;
            if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

            const float s1 = evalOsc(v.phase1, p.waveform);
            const float s2 = evalOsc(v.phase2, p.waveform);
            const float voiceSig = 0.5f * (s1 + s2) * v.env * 0.22f;

            const float gL = std::sqrt(0.5f * (1.0f - v.pan));
            const float gR = std::sqrt(0.5f * (1.0f + v.pan));
            sumL += voiceSig * gL;
            sumR += voiceSig * gR;
        }

        // Population density gently opens the filter cutoff
        const float popNorm = std::clamp(static_cast<float>(population) / 48.0f, 0.0f, 1.0f);
        const float modCutoff = std::clamp(p.cutoffHz * (1.0f + p.popMod * popNorm * 2.2f), 80.0f, sr * 0.42f);

        // 2-pole State-Variable Low-Pass Filter (Chamberlin, stability-clamped)
        const float f = std::min(0.85f, 2.0f * std::sin(3.14159265f * modCutoff / sr));
        const float q = std::clamp(1.0f - p.resonance * 0.88f, 0.12f, 1.0f);

        const float hpL = sumL - lpL2 - q * lpL1;
        lpL1 += f * hpL;
        lpL2 += f * lpL1;

        const float hpR = sumR - lpR2 - q * lpR1;
        lpR1 += f * hpR;
        lpR2 += f * lpR1;

        // Soft limiter + master gain
        const float scale = p.gain * gateGain;
        outL = std::tanh(lpL2 * scale * 1.35f);
        outR = std::tanh(lpR2 * scale * 1.35f);
    }

private:
    struct Voice {
        enum Stage { Attack, Decay };
        float phase1 = 0.0f;
        float phase2 = 0.0f;
        float freq = 220.0f;
        float env = 0.0f;
        float pan = 0.0f;
        Stage stage = Decay;
        bool active = false;
    };

    static float evalOsc(float phase, Waveform wf) noexcept {
        switch (wf) {
            case Waveform::Saw:
                return 2.0f * phase - 1.0f;
            case Waveform::Square:
                return phase < 0.5f ? 0.85f : -0.85f;
            case Waveform::Triangle:
                return 4.0f * std::abs(phase - 0.5f) - 1.0f;
            case Waveform::Sine:
                return std::sin(phase * 6.283185307f);
            default:
                return 0.0f;
        }
    }

    double sampleRate = 44100.0;
    std::array<Voice, DISP_H> voices {};
    float lpL1 = 0.0f, lpL2 = 0.0f;
    float lpR1 = 0.0f, lpR2 = 0.0f;
};

} // namespace lifesynth
