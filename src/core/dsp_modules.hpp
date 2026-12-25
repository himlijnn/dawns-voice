// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "signalsmith-stretch.h"
#include "core/denoiser.hpp"
#include "core/voice_fx_params.hpp"

namespace dawn
{

    inline float dbToLin(float db) noexcept
    {
        return std::pow(10.0f, db * 0.05f);
    }

    inline float linToDb(float lin) noexcept
    {
        return 20.0f * std::log10(std::max(std::abs(lin), 1e-6f));
    }

    // ============================================================================
    // Biquad Filter (Direct Form II Transposed)
    // ============================================================================
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = z2 = 0.0; }

        void setButterworthLP(double fs, double fc) noexcept
        {
            const double w0 = 2.0 * std::numbers::pi * std::clamp(fc, 10.0, fs * 0.49) / fs;
            const double cosw = std::cos(w0);
            const double alpha = std::sin(w0) / std::numbers::sqrt2;
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 - cosw) * 0.5) / a0;
            b1 = (1.0 - cosw) / a0;
            b2 = ((1.0 - cosw) * 0.5) / a0;
            a1 = (-2.0 * cosw) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setButterworthHP(double fs, double fc) noexcept
        {
            const double w0 = 2.0 * std::numbers::pi * std::clamp(fc, 10.0, fs * 0.49) / fs;
            const double cosw = std::cos(w0);
            const double alpha = std::sin(w0) / std::numbers::sqrt2;
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 + cosw) * 0.5) / a0;
            b1 = (-(1.0 + cosw)) / a0;
            b2 = ((1.0 + cosw) * 0.5) / a0;
            a1 = (-2.0 * cosw) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        [[nodiscard]] inline float process(float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return static_cast<float>(y);
        }
    };

    // ============================================================================
    // Lightweight Real-Time Input F0 Estimator (for UI / pitch calibration)
    // ============================================================================
    class PitchMonitor
    {
    public:
        static constexpr float kReferenceDryF0Hz = 145.0f; // Reference Asaf natural speaking F0

        void prepare(double sampleRate)
        {
            fs_ = sampleRate;
            winSize_ = std::max(512, static_cast<int>(std::round(fs_ * 0.032)));
            ring_.assign(winSize_, 0.0f);
            frame_.assign(winSize_, 0.0f);
            writeIdx_ = 0;
            sinceUpdate_ = 0;
            updateHop_ = std::max(256, winSize_ / 2);
            minLag_ = std::max(16, static_cast<int>(fs_ / 450.0));
            maxLag_ = std::min(winSize_ / 2, static_cast<int>(fs_ / 75.0));
            lastHz_ = 0.0f;
            avgHz_ = 0.0f;
        }

        void resetAverage() noexcept { avgHz_ = 0.0f; }

        float pushAndEstimate(std::span<const float> mono) noexcept
        {
            for (float s : mono)
            {
                ring_[writeIdx_] = s;
                if (++writeIdx_ >= winSize_)
                    writeIdx_ = 0;
                if (++sinceUpdate_ >= updateHop_)
                {
                    sinceUpdate_ = 0;
                    lastHz_ = estimateLocked();
                    if (lastHz_ >= 75.0f && lastHz_ <= 420.0f)
                    {
                        avgHz_ = (avgHz_ < 1.0f) ? lastHz_ : (0.92f * avgHz_ + 0.08f * lastHz_);
                    }
                }
            }
            return lastHz_;
        }

        [[nodiscard]] float averageHz() const noexcept { return avgHz_; }

        // Recommended inputPitchOffsetSt to align speaker's natural voice to reference F0
        [[nodiscard]] static float suggestedOffsetSemitones(float avgHz) noexcept
        {
            if (avgHz < 65.0f || avgHz > 450.0f)
                return 0.0f;
            return std::clamp(12.0f * std::log2(kReferenceDryF0Hz / avgHz), -12.0f, 12.0f);
        }

    private:
        float estimateLocked() noexcept
        {
            int idx = writeIdx_;
            double energy = 0.0;
            for (int i = 0; i < winSize_; ++i)
            {
                const float v = ring_[idx];
                frame_[i] = v;
                energy += static_cast<double>(v) * v;
                if (++idx >= winSize_)
                    idx = 0;
            }
            if (energy < 1e-4)
                return 0.0f;

            double bestVal = 0.0;
            int bestLag = 0;
            const int half = winSize_ / 2;
            for (int lag = minLag_; lag <= maxLag_; lag += 2)
            {
                double sum = 0.0;
                for (int i = 0; i < half; i += 2)
                {
                    sum += static_cast<double>(frame_[i]) * frame_[i + lag];
                }
                if (sum > bestVal)
                {
                    bestVal = sum;
                    bestLag = lag;
                }
            }
            if (bestLag <= 0)
                return 0.0f;

            double normE = 0.0;
            for (int i = 0; i < half; i += 2)
            {
                normE += static_cast<double>(frame_[i]) * frame_[i];
            }
            if (normE <= 1e-9 || (bestVal / normE) < 0.45)
                return 0.0f;
            return static_cast<float>(fs_ / static_cast<double>(bestLag));
        }

        double fs_ = 48000.0;
        int winSize_ = 1536;
        int writeIdx_ = 0;
        int sinceUpdate_ = 0;
        int updateHop_ = 768;
        int minLag_ = 100;
        int maxLag_ = 640;
        float lastHz_ = 0.0f;
        float avgHz_ = 0.0f;
        std::vector<float> ring_;
        std::vector<float> frame_;
    };

    // ============================================================================
    // Stage 1: ReaGate (Volume Noise Gate)
    // ============================================================================
    class NoiseGate
    {
    public:
        void prepare(double sampleRate) noexcept
        {
            fs_ = sampleRate;
            detRel_ = std::exp(-1.0 / std::max(1.0, 0.005 * fs_));
            reset();
        }

        void reset() noexcept
        {
            env_ = 0.0;
            gain_ = 0.0;
            isOpen_ = false;
            holdCounter_ = 0;
        }

        bool process(std::span<float> buf, const VoiceFXParams &p) noexcept
        {
            if (!p.gateEnabled.load(std::memory_order_relaxed))
            {
                isOpen_ = true;
                return true;
            }

            const double threshDb = p.gateThresholdDb.load(std::memory_order_relaxed);
            const double hystDb = std::abs(p.gateHysteresisDb.load(std::memory_order_relaxed));
            const double openThresh = dbToLin(static_cast<float>(threshDb));
            const double closeThresh = dbToLin(static_cast<float>(threshDb - hystDb));

            const double attMs = std::max(0.2, static_cast<double>(p.gateAttackMs.load(std::memory_order_relaxed)));
            const double relMs = std::max(1.0, static_cast<double>(p.gateReleaseMs.load(std::memory_order_relaxed)));
            const double attC = std::exp(-1.0 / ((attMs * 0.001) * fs_));
            const double relC = std::exp(-1.0 / ((relMs * 0.001) * fs_));
            const int holdSamples = static_cast<int>(std::round(p.gateHoldMs.load(std::memory_order_relaxed) * 0.001 * fs_));

            for (float &sample : buf)
            {
                const double s = std::abs(static_cast<double>(sample));
                env_ = (s > env_) ? s : (detRel_ * env_ + (1.0 - detRel_) * s);

                if (isOpen_)
                {
                    if (env_ < closeThresh)
                    {
                        if (holdCounter_ > 0)
                            --holdCounter_;
                        else
                            isOpen_ = false;
                    }
                    else
                    {
                        holdCounter_ = holdSamples;
                    }
                }
                else if (env_ >= openThresh)
                {
                    isOpen_ = true;
                    holdCounter_ = holdSamples;
                }

                const double target = isOpen_ ? 1.0 : 0.0;
                const double c = (target > gain_) ? attC : relC;
                gain_ = c * gain_ + (1.0 - c) * target;
                sample = static_cast<float>(sample * gain_);
            }
            return isOpen_;
        }

    private:
        double fs_ = 48000.0;
        double detRel_ = 0.99;
        double env_ = 0.0;
        double gain_ = 0.0;
        bool isOpen_ = false;
        int holdCounter_ = 0;
    };

    // ============================================================================
    // Stage 4: OTT (3-Band Upward/Downward Multiband Compressor)
    // ============================================================================
    class OTTCompressor
    {
    public:
        void prepare(double sampleRate) noexcept
        {
            fs_ = sampleRate;
            lp1a_.setButterworthLP(fs_, 88.3);
            lp1b_.setButterworthLP(fs_, 88.3);
            hp1a_.setButterworthHP(fs_, 88.3);
            hp1b_.setButterworthHP(fs_, 88.3);

            lp2a_.setButterworthLP(fs_, 2500.0);
            lp2b_.setButterworthLP(fs_, 2500.0);
            hp2a_.setButterworthHP(fs_, 2500.0);
            hp2b_.setButterworthHP(fs_, 2500.0);

            rmsC_ = std::exp(-1.0 / (0.005 * fs_));
            reset();
        }

        void reset() noexcept
        {
            lp1a_.reset();
            lp1b_.reset();
            hp1a_.reset();
            hp1b_.reset();
            lp2a_.reset();
            lp2b_.reset();
            hp2a_.reset();
            hp2b_.reset();
            envSq_.fill(0.0);
            gainDb_.fill(0.0);
        }

        void process(std::span<float> buf, const VoiceFXParams &p) noexcept
        {
            if (!p.ottEnabled.load(std::memory_order_relaxed))
                return;

            const float depth = std::clamp(p.ottDepth.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const double timeScale = std::max(0.1, static_cast<double>(p.ottTime.load(std::memory_order_relaxed)));
            const double upScale = std::clamp(static_cast<double>(p.ottUpward.load(std::memory_order_relaxed)), 0.0, 2.0);
            const double downScale = std::clamp(static_cast<double>(p.ottDownward.load(std::memory_order_relaxed)), 0.0, 2.0);
            const float inGain = dbToLin(p.ottInGainDb.load(std::memory_order_relaxed));
            const float outGain = dbToLin(p.ottOutGainDb.load(std::memory_order_relaxed));

            struct BandSpec
            {
                double downThresh, downRatio, upThresh, upRatio, attMs, relMs, makeupDb;
            };
            static constexpr std::array<BandSpec, 3> kSpecs{{
                {-33.8, 66.7, -40.8, 4.17, 47.8, 282.0, 10.3},
                {-30.2, 66.7, -41.8, 4.17, 22.4, 282.0, 5.7},
                {-35.5, 100.0, -40.8, 4.17, 13.5, 132.0, 10.3},
            }};

            std::array<double, 3> attC{}, relC{};
            for (size_t b = 0; b < 3; ++b)
            {
                attC[b] = std::exp(-1.0 / (std::max(0.5, kSpecs[b].attMs * timeScale) * 0.001 * fs_));
                relC[b] = std::exp(-1.0 / (std::max(5.0, kSpecs[b].relMs * timeScale) * 0.001 * fs_));
            }

            for (float &sample : buf)
            {
                const float xIn = sample * inGain;

                const float low = lp1b_.process(lp1a_.process(xIn));
                const float midHigh = hp1b_.process(hp1a_.process(xIn));
                const float mid = lp2b_.process(lp2a_.process(midHigh));
                const float high = hp2b_.process(hp2a_.process(midHigh));

                const std::array<float, 3> bands{low, mid, high};
                float sum = 0.0f;

                for (size_t b = 0; b < 3; ++b)
                {
                    const double s = bands[b];
                    envSq_[b] = rmsC_ * envSq_[b] + (1.0 - rmsC_) * (s * s);
                    const double env = std::sqrt(envSq_[b] + 1e-14);
                    const double envDb = 20.0 * std::log10(std::max(env, 1e-6));

                    double targetDb = 0.0;
                    if (envDb > kSpecs[b].downThresh && downScale > 0.0)
                    {
                        targetDb -= (envDb - kSpecs[b].downThresh) * (1.0 - 1.0 / kSpecs[b].downRatio) * downScale;
                    }
                    if (envDb < kSpecs[b].upThresh && envDb > -72.0 && upScale > 0.0)
                    {
                        const double boost = (kSpecs[b].upThresh - envDb) * (1.0 - 1.0 / kSpecs[b].upRatio) * upScale;
                        targetDb += std::min(boost, 36.0);
                    }

                    const double c = (targetDb < gainDb_[b]) ? attC[b] : relC[b];
                    gainDb_[b] = c * gainDb_[b] + (1.0 - c) * targetDb;
                    sum += bands[b] * dbToLin(static_cast<float>(gainDb_[b] + kSpecs[b].makeupDb));
                }

                const float wet = sum * outGain;
                const float out = (1.0f - depth) * xIn + depth * wet;
                sample = std::tanh(out * 0.85f) / 0.85f;
            }
        }

    private:
        double fs_ = 48000.0;
        double rmsC_ = 0.99;
        Biquad lp1a_, lp1b_, hp1a_, hp1b_;
        Biquad lp2a_, lp2b_, hp2a_, hp2b_;
        std::array<double, 3> envSq_{};
        std::array<double, 3> gainDb_{};
    };

    // ============================================================================
    // Stage 5: kHs Bitcrush (Sample & Hold @ 12.8 kHz, ADC Q = 0)
    // ============================================================================
    class Bitcrusher
    {
    public:
        void prepare(double sampleRate) noexcept
        {
            fs_ = sampleRate;
            reset();
        }

        void reset() noexcept
        {
            phase_ = 0.0;
            held_ = 0.0f;
        }

        void process(std::span<float> buf, const VoiceFXParams &p) noexcept
        {
            if (!p.bitcrushEnabled.load(std::memory_order_relaxed))
                return;

            const double targetSr = std::max(100.0, static_cast<double>(p.bitcrushSampleRateHz.load(std::memory_order_relaxed)));
            const double step = std::max(1.0, fs_ / targetSr);
            const float quantize = std::clamp(p.bitcrushQuantize.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const float bits = std::max(1.0f, p.bitcrushBits.load(std::memory_order_relaxed));
            const float mix = std::clamp(p.bitcrushMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const float halfLevels = std::pow(2.0f, bits) * 0.5f;

            for (float &sample : buf)
            {
                if (phase_ >= step)
                {
                    phase_ -= step;
                    held_ = sample;
                }
                phase_ += 1.0;

                float wet = held_;
                if (quantize > 1e-4f)
                {
                    const float q = std::round(wet * halfLevels) / halfLevels;
                    wet = (1.0f - quantize) * wet + quantize * q;
                }
                sample = (1.0f - mix) * sample + mix * wet;
            }
        }

    private:
        double fs_ = 48000.0;
        double phase_ = 0.0;
        float held_ = 0.0f;
    };

    // ============================================================================
    // Stage 6: Raum-style "Airy" 8-Channel Hadamard FDN Stereo Reverb
    // ============================================================================
    class AiryFDNReverb
    {
    public:
        static constexpr size_t kNumCh = 8;

        void prepare(double sampleRate)
        {
            fs_ = sampleRate;
            static constexpr std::array<double, kNumCh> kDelaysMs{29.7, 37.1, 41.1, 43.7, 47.9, 53.3, 59.9, 67.3};
            for (size_t c = 0; c < kNumCh; ++c)
            {
                delays_[c] = std::max(16, static_cast<int>(std::round(kDelaysMs[c] * fs_ * 0.001)));
                bufs_[c].assign(delays_[c], 0.0f);
                idxs_[c] = 0;
            }
            maxPredelay_ = static_cast<int>(std::round(0.200 * fs_)) + 1;
            predelayBuf_.assign(maxPredelay_, 0.0f);
            predelayIdx_ = 0;

            hp_.setButterworthHP(fs_, 220.0);
            lastLowcut_ = 220.0f;
            reset();
        }

        void reset() noexcept
        {
            for (size_t c = 0; c < kNumCh; ++c)
            {
                std::ranges::fill(bufs_[c], 0.0f);
                idxs_[c] = 0;
                lpState_[c] = 0.0f;
            }
            std::ranges::fill(predelayBuf_, 0.0f);
            predelayIdx_ = 0;
            hp_.reset();
        }

        void processMonoToStereo(std::span<const float> monoIn, std::span<float> outL,
                                 std::span<float> outR, const VoiceFXParams &p) noexcept
        {
            const size_t n = monoIn.size();
            if (!p.reverbEnabled.load(std::memory_order_relaxed))
            {
                for (size_t i = 0; i < n; ++i)
                    outL[i] = outR[i] = monoIn[i];
                return;
            }

            const float mix = std::clamp(p.reverbMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const double decayS = std::max(0.1, static_cast<double>(p.reverbDecayS.load(std::memory_order_relaxed)));
            const float lowcut = p.reverbLowcutHz.load(std::memory_order_relaxed);
            if (std::abs(lowcut - lastLowcut_) > 1.0f)
            {
                hp_.setButterworthHP(fs_, lowcut);
                lastLowcut_ = lowcut;
            }

            const int pdSamp = std::clamp(
                static_cast<int>(std::round(p.reverbPredelayMs.load(std::memory_order_relaxed) * 0.001 * fs_)),
                0, maxPredelay_ - 1);
            const float dampHz = std::min(p.reverbDampingHz.load(std::memory_order_relaxed), static_cast<float>(0.45 * fs_));
            const float dampA = static_cast<float>(std::exp(-2.0 * std::numbers::pi * dampHz / fs_));

            std::array<float, kNumCh> gains{};
            for (size_t c = 0; c < kNumCh; ++c)
            {
                gains[c] = static_cast<float>(std::pow(10.0, -3.0 * delays_[c] / (decayS * fs_)));
            }

            constexpr float inScale = 0.35355339f;
            constexpr float outScale = 0.35f;

            for (size_t i = 0; i < n; ++i)
            {
                const float dry = monoIn[i];
                const float hpIn = hp_.process(dry);

                predelayBuf_[predelayIdx_] = hpIn;
                int readIdx = predelayIdx_ - pdSamp;
                if (readIdx < 0)
                    readIdx += maxPredelay_;
                const float xIn = predelayBuf_[readIdx] * inScale;
                if (++predelayIdx_ >= maxPredelay_)
                    predelayIdx_ = 0;

                std::array<float, kNumCh> d{};
                for (size_t c = 0; c < kNumCh; ++c)
                    d[c] = bufs_[c][idxs_[c]];

                const float wetL = (d[0] - d[1] + d[2] - d[3] + d[4] - d[5] + d[6] - d[7]) * outScale;
                const float wetR = (d[0] + d[1] - d[2] - d[3] + d[4] + d[5] - d[6] - d[7]) * outScale;

                const float a0 = d[0] + d[1], a1 = d[0] - d[1];
                const float a2 = d[2] + d[3], a3 = d[2] - d[3];
                const float a4 = d[4] + d[5], a5 = d[4] - d[5];
                const float a6 = d[6] + d[7], a7 = d[6] - d[7];

                const float b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3;
                const float b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7;

                const std::array<float, kNumCh> mixed{
                    (b0 + b4) * inScale, (b1 + b5) * inScale,
                    (b2 + b6) * inScale, (b3 + b7) * inScale,
                    (b0 - b4) * inScale, (b1 - b5) * inScale,
                    (b2 - b6) * inScale, (b3 - b7) * inScale};

                for (size_t c = 0; c < kNumCh; ++c)
                {
                    lpState_[c] = (1.0f - dampA) * mixed[c] + dampA * lpState_[c];
                    bufs_[c][idxs_[c]] = xIn + lpState_[c] * gains[c];
                    if (++idxs_[c] >= delays_[c])
                        idxs_[c] = 0;
                }

                outL[i] = (1.0f - mix) * dry + mix * wetL;
                outR[i] = (1.0f - mix) * dry + mix * wetR;
            }
        }

    private:
        double fs_ = 48000.0;
        std::array<int, kNumCh> delays_{};
        std::array<int, kNumCh> idxs_{};
        std::array<std::vector<float>, kNumCh> bufs_{};
        std::array<float, kNumCh> lpState_{};
        std::vector<float> predelayBuf_;
        int maxPredelay_ = 1;
        int predelayIdx_ = 0;
        Biquad hp_;
        float lastLowcut_ = 220.0f;
    };

    // ============================================================================
    // Stage 7: kHs Delay (200 ms Stereo Feedback Delay)
    // ============================================================================
    class StereoDelay
    {
    public:
        void prepare(double sampleRate)
        {
            fs_ = sampleRate;
            maxSamples_ = static_cast<int>(std::round(2.0 * fs_)) + 1;
            bufL_.assign(maxSamples_, 0.0f);
            bufR_.assign(maxSamples_, 0.0f);
            idx_ = 0;
        }

        void reset() noexcept
        {
            std::ranges::fill(bufL_, 0.0f);
            std::ranges::fill(bufR_, 0.0f);
            idx_ = 0;
        }

        void process(std::span<float> L, std::span<float> R, const VoiceFXParams &p) noexcept
        {
            if (!p.delayEnabled.load(std::memory_order_relaxed))
                return;

            const int dSamp = std::clamp(
                static_cast<int>(std::round(p.delayMs.load(std::memory_order_relaxed) * 0.001 * fs_)),
                1, maxSamples_ - 1);
            const float fb = std::clamp(p.delayFeedback.load(std::memory_order_relaxed), 0.0f, 0.95f);
            const float mix = std::clamp(p.delayMix.load(std::memory_order_relaxed), 0.0f, 1.0f);

            for (size_t i = 0; i < L.size(); ++i)
            {
                int readIdx = idx_ - dSamp;
                if (readIdx < 0)
                    readIdx += maxSamples_;

                const float yL = bufL_[readIdx];
                const float yR = bufR_[readIdx];

                bufL_[idx_] = L[i] + fb * yL;
                bufR_[idx_] = R[i] + fb * yR;
                if (++idx_ >= maxSamples_)
                    idx_ = 0;

                L[i] = (1.0f - mix) * L[i] + mix * yL;
                R[i] = (1.0f - mix) * R[i] + mix * yR;
            }
        }

    private:
        double fs_ = 48000.0;
        int maxSamples_ = 1;
        int idx_ = 0;
        std::vector<float> bufL_, bufR_;
    };

    // ============================================================================
    // Stage 8: kHs Haas (Short Single-Channel Stereo Delay)
    // ============================================================================
    class HaasWidener
    {
    public:
        void prepare(double sampleRate)
        {
            fs_ = sampleRate;
            maxSamples_ = static_cast<int>(std::round(0.100 * fs_)) + 1;
            buf_.assign(maxSamples_, 0.0f);
            idx_ = 0;
        }

        void reset() noexcept
        {
            std::ranges::fill(buf_, 0.0f);
            idx_ = 0;
        }

        void process(std::span<float> L, std::span<float> R, const VoiceFXParams &p) noexcept
        {
            if (!p.haasEnabled.load(std::memory_order_relaxed))
                return;

            const int dSamp = std::clamp(
                static_cast<int>(std::round(p.haasDelayMs.load(std::memory_order_relaxed) * 0.001 * fs_)),
                0, maxSamples_ - 1);
            if (dSamp == 0)
                return;

            auto target = p.haasDelayRight.load(std::memory_order_relaxed) ? R : L;
            for (float &sample : target)
            {
                buf_[idx_] = sample;
                int readIdx = idx_ - dSamp;
                if (readIdx < 0)
                    readIdx += maxSamples_;
                sample = buf_[readIdx];
                if (++idx_ >= maxSamples_)
                    idx_ = 0;
            }
        }

    private:
        double fs_ = 48000.0;
        int maxSamples_ = 1;
        int idx_ = 0;
        std::vector<float> buf_;
    };

    // ============================================================================
    // Complete 9-Stage Real-Time Dawn Hisomeru Voice Engine
    //   [0] HPF + RNNoise + VAD Smart Trigger -> [1] ReaGate -> [2] ReaPitch #1
    //   -> [3] ReaPitch #2 -> [4] OTT -> [5] Bitcrush -> [6] Reverb -> [7] Delay -> [8] Haas
    // ============================================================================
    class DawnVoiceEngine
    {
    public:
        void prepare(double sampleRate, int maxBlockSize, bool lowLatency = true)
        {
            fs_ = sampleRate;
            maxBlockSize_ = std::max(64, maxBlockSize);

            preproc_.prepare(fs_);
            pitchMon_.prepare(fs_);
            gate_.prepare(fs_);
            ott_.prepare(fs_);
            crush_.prepare(fs_);
            reverb_.prepare(fs_);
            delay_.prepare(fs_);
            haas_.prepare(fs_);

            if (lowLatency)
            {
                const int block = static_cast<int>(std::round(fs_ * 0.050));     // 50 ms window
                const int interval = static_cast<int>(std::round(fs_ * 0.0125)); // 12.5 ms hop
                pitch1_.configure(1, block, interval, true);
                pitch2_.configure(1, block, interval, true);
            }
            else
            {
                pitch1_.presetCheaper(1, static_cast<float>(fs_), true);
                pitch2_.presetCheaper(1, static_cast<float>(fs_), true);
            }

            pitch1Latency_ = pitch1_.inputLatency() + pitch1_.outputLatency();
            pitch2Latency_ = pitch2_.inputLatency() + pitch2_.outputLatency();
            dryDelayBuf_.assign(std::max(1, pitch1Latency_ + 1), 0.0f);
            dryDelayIdx_ = 0;

            monoA_.assign(maxBlockSize_, 0.0f);
            monoB_.assign(maxBlockSize_, 0.0f);
            stereoL_.assign(maxBlockSize_, 0.0f);
            stereoR_.assign(maxBlockSize_, 0.0f);
        }

        void reset() noexcept
        {
            preproc_.reset();
            pitchMon_.resetAverage();
            gate_.reset();
            pitch1_.reset();
            pitch2_.reset();
            ott_.reset();
            crush_.reset();
            reverb_.reset();
            delay_.reset();
            haas_.reset();
            std::ranges::fill(dryDelayBuf_, 0.0f);
            dryDelayIdx_ = 0;
        }

        [[nodiscard]] int totalLatencySamples(const VoiceFXParams &p) const noexcept
        {
            if (p.bypass.load(std::memory_order_acquire))
                return 0;
            return preproc_.latencySamples(p) + pitch1Latency_ + pitch2Latency_;
        }

        [[nodiscard]] double totalLatencyMs(const VoiceFXParams &p) const noexcept
        {
            return (static_cast<double>(totalLatencySamples(p)) * 1000.0) / fs_;
        }

        // Interleaved stereo output (for miniaudio / WAV)
        void processBlockInterleaved(const float *monoIn, float *stereoOut, int numFrames,
                                     const VoiceFXParams &p, VoiceFXTelemetry *telemetry = nullptr) noexcept
        {
            const auto t0 = telemetry ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            int offset = 0;
            while (offset < numFrames)
            {
                const int chunk = std::min(numFrames - offset, maxBlockSize_);
                processChunk(monoIn + offset, stereoL_.data(), stereoR_.data(), chunk, p, telemetry);
                for (int i = 0; i < chunk; ++i)
                {
                    stereoOut[(offset + i) * 2 + 0] = stereoL_[i];
                    stereoOut[(offset + i) * 2 + 1] = stereoR_[i];
                }
                offset += chunk;
            }
            if (telemetry && numFrames > 0)
            {
                const double procUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                const double budgetUs = (static_cast<double>(numFrames) * 1e6) / fs_;
                const float pct = static_cast<float>(std::clamp((procUs / std::max(budgetUs, 1.0)) * 100.0, 0.0, 999.0));
                const float prev = telemetry->cpuLoadPct.load(std::memory_order_relaxed);
                telemetry->cpuLoadPct.store(0.85f * prev + 0.15f * pct, std::memory_order_relaxed);
            }
        }

        // Planar stereo output (for OBS audio filter plugins & VST/CLAP hosts)
        void processBlockPlanar(const float *monoIn, float *outL, float *outR, int numFrames,
                                const VoiceFXParams &p, VoiceFXTelemetry *telemetry = nullptr) noexcept
        {
            int offset = 0;
            while (offset < numFrames)
            {
                const int chunk = std::min(numFrames - offset, maxBlockSize_);
                processChunk(monoIn + offset, outL + offset, outR + offset, chunk, p, telemetry);
                offset += chunk;
            }
        }

    private:
        void processChunk(const float *monoIn, float *outL, float *outR, int n,
                          const VoiceFXParams &p, VoiceFXTelemetry *telemetry) noexcept
        {
            const float inGain = dbToLin(p.inputGainDb.load(std::memory_order_relaxed));
            double inSqSum = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float s = monoIn[i] * inGain;
                monoA_[i] = s;
                inSqSum += static_cast<double>(s) * s;
            }

            const std::span<float> sMonoA{monoA_.data(), static_cast<size_t>(n)};
            const std::span<float> sOutL{outL, static_cast<size_t>(n)};
            const std::span<float> sOutR{outR, static_cast<size_t>(n)};

            if (telemetry)
            {
                const float inRms = static_cast<float>(std::sqrt(inSqSum / std::max(1, n)));
                telemetry->inputRmsDb.store(linToDb(inRms), std::memory_order_relaxed);
            }

            if (p.bypass.load(std::memory_order_acquire))
            {
                wasBypassed_ = true;
                float peak = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float s = monoIn[i]; // True hardware-style dry bypass
                    outL[i] = outR[i] = s;
                    peak = std::max(peak, std::abs(s));
                }
                if (telemetry)
                {
                    const float inRmsDb = telemetry->inputRmsDb.load(std::memory_order_relaxed);
                    telemetry->denoisedRmsDb.store(inRmsDb, std::memory_order_relaxed);
                    telemetry->vadProb.store(0.0f, std::memory_order_relaxed);
                    telemetry->vadGateOpen.store(false, std::memory_order_relaxed);
                    telemetry->noiseGateOpen.store(true, std::memory_order_relaxed);
                    telemetry->inputPitchHz.store(pitchMon_.pushAndEstimate(std::span<const float>{monoIn, static_cast<size_t>(n)}),
                                                  std::memory_order_relaxed);
                    telemetry->avgVoicePitchHz.store(pitchMon_.averageHz(), std::memory_order_relaxed);
                    telemetry->outputPeakLDb.store(linToDb(peak), std::memory_order_relaxed);
                    telemetry->outputPeakRDb.store(linToDb(peak), std::memory_order_relaxed);
                }
                return;
            }

            if (wasBypassed_)
            {
                // Flush stale reverb/delay/pitch history before re-entering FX processing
                reset();
                wasBypassed_ = false;
            }

            // 0. HPF + RNNoise Denoiser + VAD Smart Voice Trigger
            preproc_.process(sMonoA, p);

            if (telemetry)
            {
                double denSq = 0.0;
                for (float s : sMonoA)
                    denSq += static_cast<double>(s) * s;
                const float denRms = static_cast<float>(std::sqrt(denSq / std::max(1, n)));
                telemetry->denoisedRmsDb.store(linToDb(denRms), std::memory_order_relaxed);
                telemetry->vadProb.store(preproc_.lastVadProb(), std::memory_order_relaxed);
                telemetry->vadGateOpen.store(preproc_.isVadGateOpen(), std::memory_order_relaxed);
                telemetry->inputPitchHz.store(pitchMon_.pushAndEstimate(sMonoA), std::memory_order_relaxed);
                telemetry->avgVoicePitchHz.store(pitchMon_.averageHz(), std::memory_order_relaxed);
            }

            // 1. ReaGate
            const bool gateOpen = gate_.process(sMonoA, p);
            if (telemetry)
                telemetry->noiseGateOpen.store(gateOpen, std::memory_order_relaxed);

            // 2. ReaPitch #1 (+1 st, dry 0 dB + wet 0 dB, latency-aligned dry path)
            if (p.pitch1Enabled.load(std::memory_order_relaxed))
            {
                pitch1_.setTransposeSemitones(p.pitch1Semitones.load(std::memory_order_relaxed));
                pitch1_.setFormantSemitones(0.0f, true);

                float *inPtrs[1] = {monoA_.data()};
                float *outPtrs[1] = {monoB_.data()};
                pitch1_.process(inPtrs, n, outPtrs, n);

                const float dryG = dbToLin(p.pitch1DryDb.load(std::memory_order_relaxed));
                const float wetG = dbToLin(p.pitch1WetDb.load(std::memory_order_relaxed));
                const int bufLen = static_cast<int>(dryDelayBuf_.size());

                for (int i = 0; i < n; ++i)
                {
                    dryDelayBuf_[dryDelayIdx_] = monoA_[i];
                    int readIdx = dryDelayIdx_ - pitch1Latency_;
                    if (readIdx < 0)
                        readIdx += bufLen;
                    const float alignedDry = dryDelayBuf_[readIdx];
                    if (++dryDelayIdx_ >= bufLen)
                        dryDelayIdx_ = 0;

                    monoA_[i] = dryG * alignedDry + wetG * monoB_[i];
                }
            }

            // 3. ReaPitch #2 (+7 st + inputPitchOffset, formant +1.5 st + inputFormantOffset)
            if (p.pitch2Enabled.load(std::memory_order_relaxed))
            {
                const float st2 = p.pitch2Semitones.load(std::memory_order_relaxed) + p.inputPitchOffsetSt.load(std::memory_order_relaxed);
                const float fmt2 = p.pitch2FormantSemitones.load(std::memory_order_relaxed) + p.inputFormantOffsetSt.load(std::memory_order_relaxed);
                pitch2_.setTransposeSemitones(st2);
                pitch2_.setFormantSemitones(fmt2, true);

                float *inPtrs[1] = {monoA_.data()};
                float *outPtrs[1] = {monoB_.data()};
                pitch2_.process(inPtrs, n, outPtrs, n);

                const float wetG = dbToLin(p.pitch2WetDb.load(std::memory_order_relaxed));
                for (int i = 0; i < n; ++i)
                    monoA_[i] = monoB_[i] * wetG;
            }

            // 4. OTT
            ott_.process(sMonoA, p);

            // 5. kHs Bitcrush
            crush_.process(sMonoA, p);

            // 6. Raum-style Airy Reverb (mono -> stereo)
            reverb_.processMonoToStereo(sMonoA, sOutL, sOutR, p);

            // 7. kHs Delay
            delay_.process(sOutL, sOutR, p);

            // 8. kHs Haas
            haas_.process(sOutL, sOutR, p);

            // Master gain & gentle safety clip
            const float masterG = dbToLin(p.masterGainDb.load(std::memory_order_relaxed));
            float peakL = 0.0f, peakR = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float l = std::clamp(std::tanh(outL[i] * masterG * 0.95f) / 0.95f, -0.99f, 0.99f);
                const float r = std::clamp(std::tanh(outR[i] * masterG * 0.95f) / 0.95f, -0.99f, 0.99f);
                outL[i] = l;
                outR[i] = r;
                peakL = std::max(peakL, std::abs(l));
                peakR = std::max(peakR, std::abs(r));
            }

            if (telemetry)
            {
                telemetry->outputPeakLDb.store(linToDb(peakL), std::memory_order_relaxed);
                telemetry->outputPeakRDb.store(linToDb(peakR), std::memory_order_relaxed);
            }
        }

        double fs_ = 48000.0;
        int maxBlockSize_ = 512;
        bool wasBypassed_ = false;

        RNNoisePreprocessor preproc_;
        PitchMonitor pitchMon_;
        NoiseGate gate_;
        signalsmith::stretch::SignalsmithStretch<float> pitch1_{1337L};
        signalsmith::stretch::SignalsmithStretch<float> pitch2_{7331L};
        OTTCompressor ott_;
        Bitcrusher crush_;
        AiryFDNReverb reverb_;
        StereoDelay delay_;
        HaasWidener haas_;

        int pitch1Latency_ = 0;
        int pitch2Latency_ = 0;
        std::vector<float> dryDelayBuf_;
        int dryDelayIdx_ = 0;

        std::vector<float> monoA_;
        std::vector<float> monoB_;
        std::vector<float> stereoL_;
        std::vector<float> stereoR_;
    };

} // namespace dawn
