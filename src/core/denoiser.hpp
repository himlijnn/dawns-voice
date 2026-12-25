// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "rnnoise.h"
#include "core/voice_fx_params.hpp"

namespace dawn
{

    // Stage 0: High-Pass Filter + RNNoise Real-Time Denoiser + VAD Smart Trigger
    // with Retroactive Look-Ahead (prevents clipping the first consonant of speech).
    class RNNoisePreprocessor
    {
    public:
        static constexpr int kFrameSize = 480; // RNNoise fixed 10 ms @ 48 kHz

        RNNoisePreprocessor() = default;
        ~RNNoisePreprocessor() { destroyState(); }

        RNNoisePreprocessor(const RNNoisePreprocessor &) = delete;
        RNNoisePreprocessor &operator=(const RNNoisePreprocessor &) = delete;

        void prepare(double sampleRate)
        {
            fs_ = sampleRate;
            destroyState();
            state_ = rnnoise_create(nullptr);

            // Pre-allocate arbitrary-block-size FIFO (1 frame latency = 480 samples)
            inFifo_.assign(kFrameSize, 0.0f);
            outFifo_.assign(kFrameSize, 0.0f);
            dryFifo_.assign(kFrameSize, 0.0f);
            inPos_ = 0;
            outPos_ = 0;

            // Pre-allocate look-ahead delay line (up to 60 ms)
            maxLookahead_ = std::max(1, static_cast<int>(std::round(0.060 * fs_))) + 1;
            lookaheadBuf_.assign(maxLookahead_, 0.0f);
            lookaheadIdx_ = 0;

            // High-pass filter (2nd-order Butterworth)
            setHpf(80.0);
            lastHpfHz_ = 80.0f;

            vadProb_ = 0.0f;
            vadGain_ = 0.0f;
            vadOpen_ = false;
            graceCounter_ = 0;
        }

        void reset() noexcept
        {
            if (state_)
            {
                rnnoise_init(state_, nullptr);
            }
            std::ranges::fill(inFifo_, 0.0f);
            std::ranges::fill(outFifo_, 0.0f);
            std::ranges::fill(dryFifo_, 0.0f);
            std::ranges::fill(lookaheadBuf_, 0.0f);
            inPos_ = outPos_ = lookaheadIdx_ = 0;
            hpZ1_ = hpZ2_ = 0.0;
            vadProb_ = 0.0f;
            vadGain_ = 0.0f;
            vadOpen_ = false;
            graceCounter_ = 0;
        }

        [[nodiscard]] int latencySamples(const VoiceFXParams &p) const noexcept
        {
            int lat = 0;
            if (p.rnnoiseEnabled.load(std::memory_order_relaxed))
            {
                lat += kFrameSize;
                if (p.vadGateEnabled.load(std::memory_order_relaxed))
                {
                    const float laMs = std::clamp(p.vadLookaheadMs.load(std::memory_order_relaxed), 0.0f, 55.0f);
                    lat += static_cast<int>(std::round(laMs * 0.001 * fs_));
                }
            }
            return lat;
        }

        [[nodiscard]] float lastVadProb() const noexcept { return vadProb_; }
        [[nodiscard]] bool isVadGateOpen() const noexcept { return vadOpen_; }

        void process(std::span<float> buf, const VoiceFXParams &p) noexcept
        {
            const bool hpfOn = p.hpfEnabled.load(std::memory_order_relaxed);
            const bool rnnOn = p.rnnoiseEnabled.load(std::memory_order_relaxed);
            const bool vadOn = rnnOn && p.vadGateEnabled.load(std::memory_order_relaxed);

            // 0a. Optional 80 Hz HPF (removes plosives / desk rumble before RNNoise)
            if (hpfOn)
            {
                const float fc = std::clamp(p.hpfFreqHz.load(std::memory_order_relaxed), 20.0f, 300.0f);
                if (std::abs(fc - lastHpfHz_) > 1.0f)
                {
                    setHpf(fc);
                    lastHpfHz_ = fc;
                }
                for (float &s : buf)
                {
                    const double y = hpB0_ * s + hpZ1_;
                    hpZ1_ = hpB1_ * s - hpA1_ * y + hpZ2_;
                    hpZ2_ = hpB2_ * s - hpA2_ * y;
                    s = static_cast<float>(y);
                }
            }

            if (!rnnOn || !state_)
            {
                vadProb_ = 1.0f;
                vadOpen_ = true;
                return;
            }

            const float mix = std::clamp(p.rnnoiseMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const float vadThresh = std::clamp(p.vadThreshold.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const int graceSamples = std::max(0, static_cast<int>(std::round(
                                                     std::clamp(p.vadGraceMs.load(std::memory_order_relaxed), 0.0f, 2000.0f) * 0.001 * fs_)));
            const int lookaheadSamp = std::clamp(
                static_cast<int>(std::round(
                    std::clamp(p.vadLookaheadMs.load(std::memory_order_relaxed), 0.0f, 55.0f) * 0.001 * fs_)),
                0, maxLookahead_ - 1);

            // Smooth 5 ms attack / 60 ms release for VAD voice gate
            const float attC = static_cast<float>(std::exp(-1.0 / std::max(1.0, 0.005 * fs_)));
            const float relC = static_cast<float>(std::exp(-1.0 / std::max(1.0, 0.060 * fs_)));

            for (float &sample : buf)
            {
                // Pull one previously-processed sample while pushing one new sample into 480-FIFO
                const float dryAligned = dryFifo_[outPos_];
                const float wetSample = outFifo_[outPos_];
                const float denoised = (1.0f - mix) * dryAligned + mix * wetSample;

                inFifo_[inPos_] = sample * 32768.0f;
                dryFifo_[inPos_] = sample;
                ++inPos_;
                ++outPos_;

                if (inPos_ >= kFrameSize)
                {
                    // Run RNNoise on full 480-sample frame (10 ms @ 48 kHz)
                    std::array<float, kFrameSize> tmpOut{};
                    vadProb_ = rnnoise_process_frame(state_, tmpOut.data(), inFifo_.data());
                    for (int k = 0; k < kFrameSize; ++k)
                    {
                        outFifo_[k] = tmpOut[k] * (1.0f / 32768.0f);
                    }
                    inPos_ = 0;
                    outPos_ = 0;
                }

                if (vadOn)
                {
                    // Retroactive look-ahead: delay denoised audio by ~25 ms so when VAD triggers,
                    // the initial consonant already buffered is smoothly faded in without clipping!
                    lookaheadBuf_[lookaheadIdx_] = denoised;
                    int readIdx = lookaheadIdx_ - lookaheadSamp;
                    if (readIdx < 0)
                        readIdx += maxLookahead_;
                    const float delayed = lookaheadBuf_[readIdx];
                    if (++lookaheadIdx_ >= maxLookahead_)
                        lookaheadIdx_ = 0;

                    if (vadProb_ >= vadThresh)
                    {
                        vadOpen_ = true;
                        graceCounter_ = graceSamples;
                    }
                    else if (vadOpen_)
                    {
                        if (graceCounter_ > 0)
                            --graceCounter_;
                        else
                            vadOpen_ = false;
                    }

                    const float target = vadOpen_ ? 1.0f : 0.0f;
                    const float c = (target > vadGain_) ? attC : relC;
                    vadGain_ = c * vadGain_ + (1.0f - c) * target;
                    sample = delayed * vadGain_;
                }
                else
                {
                    vadOpen_ = true;
                    sample = denoised;
                }
            }
        }

    private:
        void destroyState() noexcept
        {
            if (state_)
            {
                rnnoise_destroy(state_);
                state_ = nullptr;
            }
        }

        void setHpf(double fc) noexcept
        {
            const double w0 = 2.0 * std::numbers::pi * std::clamp(fc, 10.0, fs_ * 0.45) / fs_;
            const double cosw = std::cos(w0);
            const double alpha = std::sin(w0) / std::numbers::sqrt2;
            const double a0 = 1.0 + alpha;
            hpB0_ = ((1.0 + cosw) * 0.5) / a0;
            hpB1_ = (-(1.0 + cosw)) / a0;
            hpB2_ = ((1.0 + cosw) * 0.5) / a0;
            hpA1_ = (-2.0 * cosw) / a0;
            hpA2_ = (1.0 - alpha) / a0;
        }

        double fs_ = 48000.0;
        DenoiseState *state_ = nullptr;

        std::vector<float> inFifo_;
        std::vector<float> outFifo_;
        std::vector<float> dryFifo_;
        int inPos_ = 0;
        int outPos_ = 0;

        std::vector<float> lookaheadBuf_;
        int maxLookahead_ = 1;
        int lookaheadIdx_ = 0;

        double hpB0_ = 1.0, hpB1_ = 0.0, hpB2_ = 0.0, hpA1_ = 0.0, hpA2_ = 0.0;
        double hpZ1_ = 0.0, hpZ2_ = 0.0;
        float lastHpfHz_ = 80.0f;

        float vadProb_ = 0.0f;
        float vadGain_ = 0.0f;
        bool vadOpen_ = false;
        int graceCounter_ = 0;
    };

} // namespace dawn
