// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>

namespace dawn
{

    // Lock-free parameter bus shared between audio callback, CLI/TUI, Qt GUI, and OBS plugin.
    struct VoiceFXParams
    {
        // Global bypass & input voice calibration
        std::atomic<bool> bypass{false};
        std::atomic<float> inputPitchOffsetSt{0.0f};
        std::atomic<float> inputFormantOffsetSt{0.0f};
        std::atomic<float> inputGainDb{0.0f};
        std::atomic<float> masterGainDb{0.0f};

        // 0. Preprocessing: HPF + RNNoise Denoiser + VAD Smart Voice Trigger
        std::atomic<bool> hpfEnabled{true};
        std::atomic<float> hpfFreqHz{80.0f};
        std::atomic<bool> rnnoiseEnabled{true};
        std::atomic<float> rnnoiseMix{1.0f};
        std::atomic<bool> vadGateEnabled{true};
        std::atomic<float> vadThreshold{0.55f};   // 0..1 voice probability threshold
        std::atomic<float> vadGraceMs{220.0f};    // Hold time after voice stops (ms)
        std::atomic<float> vadLookaheadMs{25.0f}; // Retroactive pre-roll to avoid clipping onset (ms)

        // 1. ReaGate (Volume Noise Gate)
        std::atomic<bool> gateEnabled{true};
        std::atomic<float> gateThresholdDb{-37.8f};
        std::atomic<float> gateAttackMs{3.0f};
        std::atomic<float> gateHoldMs{0.0f};
        std::atomic<float> gateReleaseMs{100.0f};
        std::atomic<float> gateHysteresisDb{0.0f};

        // 2. ReaPitch #1 (Micro-detuned dual layer)
        std::atomic<bool> pitch1Enabled{true};
        std::atomic<float> pitch1Semitones{1.0f};
        std::atomic<float> pitch1DryDb{0.0f};
        std::atomic<float> pitch1WetDb{0.0f};

        // 3. ReaPitch #2 (Character pitch & formant shaping)
        std::atomic<bool> pitch2Enabled{true};
        std::atomic<float> pitch2Semitones{7.0f};
        std::atomic<float> pitch2FormantSemitones{1.5f}; // Verified p15 match
        std::atomic<float> pitch2WetDb{0.0f};

        // 4. OTT (3-band upward/downward multiband compressor)
        std::atomic<bool> ottEnabled{true};
        std::atomic<float> ottDepth{1.0f};
        std::atomic<float> ottTime{1.0f};
        std::atomic<float> ottUpward{1.0f};
        std::atomic<float> ottDownward{1.0f};
        std::atomic<float> ottInGainDb{0.0f};
        std::atomic<float> ottOutGainDb{7.5f};

        // 5. kHs Bitcrush
        std::atomic<bool> bitcrushEnabled{true};
        std::atomic<float> bitcrushSampleRateHz{12800.0f};
        std::atomic<float> bitcrushQuantize{0.0f};
        std::atomic<float> bitcrushBits{16.0f};
        std::atomic<float> bitcrushMix{1.0f};

        // 6. Raum-style Airy FDN Reverb
        std::atomic<bool> reverbEnabled{true};
        std::atomic<float> reverbMix{0.205f};
        std::atomic<float> reverbDecayS{2.2f};
        std::atomic<float> reverbPredelayMs{15.0f};
        std::atomic<float> reverbDampingHz{11000.0f};
        std::atomic<float> reverbLowcutHz{220.0f};

        // 7. kHs Delay
        std::atomic<bool> delayEnabled{true};
        std::atomic<float> delayMs{200.0f};
        std::atomic<float> delayFeedback{0.25f};
        std::atomic<float> delayMix{0.15f};

        // 8. kHs Haas
        std::atomic<bool> haasEnabled{true};
        std::atomic<float> haasDelayMs{10.0f};
        std::atomic<bool> haasDelayRight{true};

        void resetDefaults() noexcept
        {
            // Note: intentionally do NOT reset `bypass` here so switching presets or
            // resetting parameters never overrides the user's active Bypass state.
            inputPitchOffsetSt.store(0.0f, std::memory_order_relaxed);
            inputFormantOffsetSt.store(0.0f, std::memory_order_relaxed);
            inputGainDb.store(0.0f, std::memory_order_relaxed);
            masterGainDb.store(0.0f, std::memory_order_relaxed);

            hpfEnabled.store(true, std::memory_order_relaxed);
            hpfFreqHz.store(80.0f, std::memory_order_relaxed);
            rnnoiseEnabled.store(true, std::memory_order_relaxed);
            rnnoiseMix.store(1.0f, std::memory_order_relaxed);
            vadGateEnabled.store(true, std::memory_order_relaxed);
            vadThreshold.store(0.55f, std::memory_order_relaxed);
            vadGraceMs.store(220.0f, std::memory_order_relaxed);
            vadLookaheadMs.store(25.0f, std::memory_order_relaxed);

            gateEnabled.store(true, std::memory_order_relaxed);
            gateThresholdDb.store(-37.8f, std::memory_order_relaxed);
            gateAttackMs.store(3.0f, std::memory_order_relaxed);
            gateHoldMs.store(0.0f, std::memory_order_relaxed);
            gateReleaseMs.store(100.0f, std::memory_order_relaxed);
            gateHysteresisDb.store(0.0f, std::memory_order_relaxed);

            pitch1Enabled.store(true, std::memory_order_relaxed);
            pitch1Semitones.store(1.0f, std::memory_order_relaxed);
            pitch1DryDb.store(0.0f, std::memory_order_relaxed);
            pitch1WetDb.store(0.0f, std::memory_order_relaxed);

            pitch2Enabled.store(true, std::memory_order_relaxed);
            pitch2Semitones.store(7.0f, std::memory_order_relaxed);
            pitch2FormantSemitones.store(1.5f, std::memory_order_relaxed);
            pitch2WetDb.store(0.0f, std::memory_order_relaxed);

            ottEnabled.store(true, std::memory_order_relaxed);
            ottDepth.store(1.0f, std::memory_order_relaxed);
            ottTime.store(1.0f, std::memory_order_relaxed);
            ottUpward.store(1.0f, std::memory_order_relaxed);
            ottDownward.store(1.0f, std::memory_order_relaxed);
            ottInGainDb.store(0.0f, std::memory_order_relaxed);
            ottOutGainDb.store(7.5f, std::memory_order_relaxed);

            bitcrushEnabled.store(true, std::memory_order_relaxed);
            bitcrushSampleRateHz.store(12800.0f, std::memory_order_relaxed);
            bitcrushQuantize.store(0.0f, std::memory_order_relaxed);
            bitcrushBits.store(16.0f, std::memory_order_relaxed);
            bitcrushMix.store(1.0f, std::memory_order_relaxed);

            reverbEnabled.store(true, std::memory_order_relaxed);
            reverbMix.store(0.205f, std::memory_order_relaxed);
            reverbDecayS.store(2.2f, std::memory_order_relaxed);
            reverbPredelayMs.store(15.0f, std::memory_order_relaxed);
            reverbDampingHz.store(11000.0f, std::memory_order_relaxed);
            reverbLowcutHz.store(220.0f, std::memory_order_relaxed);

            delayEnabled.store(true, std::memory_order_relaxed);
            delayMs.store(200.0f, std::memory_order_relaxed);
            delayFeedback.store(0.25f, std::memory_order_relaxed);
            delayMix.store(0.15f, std::memory_order_relaxed);

            haasEnabled.store(true, std::memory_order_relaxed);
            haasDelayMs.store(10.0f, std::memory_order_relaxed);
            haasDelayRight.store(true, std::memory_order_relaxed);
        }
    };

    // Lock-free real-time telemetry emitted by audio thread for TUI / Qt meters.
    struct VoiceFXTelemetry
    {
        std::atomic<float> inputRmsDb{-120.0f};
        std::atomic<float> denoisedRmsDb{-120.0f};
        std::atomic<float> outputPeakLDb{-120.0f};
        std::atomic<float> outputPeakRDb{-120.0f};
        std::atomic<float> vadProb{0.0f};
        std::atomic<float> inputPitchHz{0.0f};
        std::atomic<float> avgVoicePitchHz{0.0f};
        std::atomic<float> cpuLoadPct{0.0f};
        std::atomic<bool> vadGateOpen{false};
        std::atomic<bool> noiseGateOpen{false};
    };

} // namespace dawn
