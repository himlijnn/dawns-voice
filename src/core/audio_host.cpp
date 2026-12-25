// SPDX-License-Identifier: MPL-2.0
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "core/audio_host.hpp"

#include <chrono>
#include <cstring>

namespace dawn
{

    AudioDeviceList enumerateAudioDevices()
    {
        AudioDeviceList list;
        ma_context ctx;
        if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS)
            return list;

        ma_device_info *pPlay = nullptr;
        ma_uint32 playCount = 0;
        ma_device_info *pCap = nullptr;
        ma_uint32 capCount = 0;

        if (ma_context_get_devices(&ctx, &pPlay, &playCount, &pCap, &capCount) == MA_SUCCESS)
        {
            for (ma_uint32 i = 0; i < capCount; ++i)
            {
                list.capture.push_back({static_cast<int>(i), pCap[i].name, pCap[i].isDefault != 0});
            }
            for (ma_uint32 i = 0; i < playCount; ++i)
            {
                list.playback.push_back({static_cast<int>(i), pPlay[i].name, pPlay[i].isDefault != 0});
            }
        }

        ma_context_uninit(&ctx);
        return list;
    }

    OfflineResult processWavOffline(const std::string &inPath,
                                    const std::string &outPath,
                                    const VoiceFXParams &params,
                                    int blockSize,
                                    bool lowLatency)
    {
        OfflineResult res;
        ma_decoder_config decCfg = ma_decoder_config_init(ma_format_f32, 1, 0);
        ma_decoder decoder;
        if (ma_decoder_init_file(inPath.c_str(), &decCfg, &decoder) != MA_SUCCESS)
        {
            res.error = "Failed to open input audio: " + inPath;
            return res;
        }

        const ma_uint32 fs = decoder.outputSampleRate;
        DawnVoiceEngine engine;
        engine.prepare(static_cast<double>(fs), blockSize, lowLatency);

        ma_encoder_config encCfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, 2, fs);
        ma_encoder encoder;
        if (ma_encoder_init_file(outPath.c_str(), &encCfg, &encoder) != MA_SUCCESS)
        {
            ma_decoder_uninit(&decoder);
            res.error = "Failed to create output WAV: " + outPath;
            return res;
        }

        std::vector<float> inBuf(blockSize, 0.0f);
        std::vector<float> outBuf(blockSize * 2, 0.0f);

        const int latency = engine.totalLatencySamples(params);
        int toDiscard = latency;
        ma_uint64 totalFramesIn = 0;

        const auto t0 = std::chrono::steady_clock::now();

        while (true)
        {
            ma_uint64 framesRead = 0;
            ma_decoder_read_pcm_frames(&decoder, inBuf.data(), blockSize, &framesRead);
            if (framesRead == 0)
                break;
            totalFramesIn += framesRead;

            if (static_cast<int>(framesRead) < blockSize)
            {
                std::fill(inBuf.begin() + framesRead, inBuf.end(), 0.0f);
            }

            engine.processBlockInterleaved(inBuf.data(), outBuf.data(), static_cast<int>(framesRead), params);

            const int n = static_cast<int>(framesRead);
            if (toDiscard >= n)
            {
                toDiscard -= n;
            }
            else if (toDiscard > 0)
            {
                ma_encoder_write_pcm_frames(&encoder, outBuf.data() + toDiscard * 2, n - toDiscard, nullptr);
                toDiscard = 0;
            }
            else
            {
                ma_encoder_write_pcm_frames(&encoder, outBuf.data(), n, nullptr);
            }
        }

        int remaining = latency;
        std::ranges::fill(inBuf, 0.0f);
        while (remaining > 0)
        {
            const int chunk = std::min(remaining, blockSize);
            engine.processBlockInterleaved(inBuf.data(), outBuf.data(), chunk, params);
            ma_encoder_write_pcm_frames(&encoder, outBuf.data(), chunk, nullptr);
            remaining -= chunk;
        }

        const auto t1 = std::chrono::steady_clock::now();
        ma_encoder_uninit(&encoder);
        ma_decoder_uninit(&decoder);

        res.ok = true;
        res.sampleRate = static_cast<int>(fs);
        res.audioSeconds = static_cast<double>(totalFramesIn) / static_cast<double>(fs);
        res.elapsedSeconds = std::chrono::duration<double>(t1 - t0).count();
        res.latencySamples = latency;
        res.latencyMs = engine.totalLatencyMs(params);
        return res;
    }

    struct LiveAudioHost::Impl
    {
        ma_context ctx{};
        ma_device device{};
        bool ctxInit = false;
        bool devInit = false;
        bool running = false;

        DawnVoiceEngine engine;
        VoiceFXParams *params = nullptr;
        VoiceFXTelemetry *telemetry = nullptr;
        std::string capName = "System Default";
        std::string playName = "System Default";

        static void callback(ma_device *pDev, void *pOut, const void *pIn, ma_uint32 frameCount) noexcept
        {
            auto *self = static_cast<Impl *>(pDev->pUserData);
            auto *outStereo = static_cast<float *>(pOut);
            const auto *inMono = static_cast<const float *>(pIn);
            if (!self || !self->params || !inMono || !outStereo)
            {
                if (outStereo)
                    std::memset(outStereo, 0, frameCount * 2 * sizeof(float));
                return;
            }
            self->engine.processBlockInterleaved(inMono, outStereo, static_cast<int>(frameCount),
                                                 *self->params, self->telemetry);
        }
    };

    LiveAudioHost::LiveAudioHost() : impl_(new Impl()) {}
    LiveAudioHost::~LiveAudioHost()
    {
        stop();
        delete impl_;
        impl_ = nullptr;
    }

    bool LiveAudioHost::start(int captureDevIdx,
                              int playbackDevIdx,
                              int sampleRate,
                              int blockSize,
                              bool lowLatency,
                              VoiceFXParams &params,
                              VoiceFXTelemetry &telemetry,
                              std::string &errorOut)
    {
        stop();
        if (ma_context_init(nullptr, 0, nullptr, &impl_->ctx) != MA_SUCCESS)
        {
            errorOut = "Failed to initialize miniaudio context.";
            return false;
        }
        impl_->ctxInit = true;

        ma_device_info *pPlay = nullptr;
        ma_uint32 playCount = 0;
        ma_device_info *pCap = nullptr;
        ma_uint32 capCount = 0;
        ma_context_get_devices(&impl_->ctx, &pPlay, &playCount, &pCap, &capCount);

        impl_->engine.prepare(static_cast<double>(sampleRate), std::max(blockSize, 2048), lowLatency);
        impl_->params = &params;
        impl_->telemetry = &telemetry;

        ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
        cfg.sampleRate = static_cast<ma_uint32>(sampleRate);
        cfg.periodSizeInFrames = static_cast<ma_uint32>(blockSize);
        cfg.capture.format = ma_format_f32;
        cfg.capture.channels = 1;
        cfg.playback.format = ma_format_f32;
        cfg.playback.channels = 2;
        cfg.dataCallback = &Impl::callback;
        cfg.pUserData = impl_;

        if (captureDevIdx >= 0 && captureDevIdx < static_cast<int>(capCount))
        {
            cfg.capture.pDeviceID = &pCap[captureDevIdx].id;
            impl_->capName = pCap[captureDevIdx].name;
        }
        else
        {
            impl_->capName = "System Default";
        }

        if (playbackDevIdx >= 0 && playbackDevIdx < static_cast<int>(playCount))
        {
            cfg.playback.pDeviceID = &pPlay[playbackDevIdx].id;
            impl_->playName = pPlay[playbackDevIdx].name;
        }
        else
        {
            impl_->playName = "System Default";
        }

        if (ma_device_init(&impl_->ctx, &cfg, &impl_->device) != MA_SUCCESS)
        {
            errorOut = "Failed to open duplex audio device.";
            stop();
            return false;
        }
        impl_->devInit = true;

        if (ma_device_start(&impl_->device) != MA_SUCCESS)
        {
            errorOut = "Failed to start audio stream.";
            stop();
            return false;
        }

        impl_->running = true;
        return true;
    }

    void LiveAudioHost::stop()
    {
        if (!impl_)
            return;
        if (impl_->devInit)
        {
            ma_device_uninit(&impl_->device);
            impl_->devInit = false;
        }
        if (impl_->ctxInit)
        {
            ma_context_uninit(&impl_->ctx);
            impl_->ctxInit = false;
        }
        impl_->running = false;
    }

    bool LiveAudioHost::isRunning() const noexcept { return impl_ && impl_->running; }

    double LiveAudioHost::currentLatencyMs(const VoiceFXParams &params) const noexcept
    {
        return impl_ ? impl_->engine.totalLatencyMs(params) : 0.0;
    }

    std::string LiveAudioHost::activeCaptureName() const { return impl_ ? impl_->capName : ""; }
    std::string LiveAudioHost::activePlaybackName() const { return impl_ ? impl_->playName : ""; }

} // namespace dawn
