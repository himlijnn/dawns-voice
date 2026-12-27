// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include "core/dsp_modules.hpp"

namespace dawn
{

    struct AudioDeviceInfo
    {
        int index = -1;
        std::string name;
        bool isDefault = false;
    };

    struct AudioDeviceList
    {
        std::vector<AudioDeviceInfo> capture;
        std::vector<AudioDeviceInfo> playback;
    };

    struct OfflineResult
    {
        bool ok = false;
        std::string error;
        double audioSeconds = 0.0;
        double elapsedSeconds = 0.0;
        int sampleRate = 0;
        int latencySamples = 0;
        double latencyMs = 0.0;
    };

    // Enumerate OS capture (microphones) and playback (speakers / virtual cables) devices.
    AudioDeviceList enumerateAudioDevices();

    // Offline WAV file processor using the exact same real-time streaming engine.
    OfflineResult processWavOffline(const std::string &inPath,
                                    const std::string &outPath,
                                    const VoiceFXParams &params,
                                    int blockSize = 256,
                                    bool lowLatency = true);

    // Cross-platform full-duplex real-time audio host (WASAPI / CoreAudio / PulseAudio / ALSA).
    class LiveAudioHost
    {
    public:
        LiveAudioHost();
        ~LiveAudioHost();

        LiveAudioHost(const LiveAudioHost &) = delete;
        LiveAudioHost &operator=(const LiveAudioHost &) = delete;

        bool start(int captureDevIdx,
                   const std::vector<int> &playbackDevIndices,
                   int sampleRate,
                   int blockSize,
                   bool lowLatency,
                   VoiceFXParams &params,
                   VoiceFXTelemetry &telemetry,
                   std::string &errorOut);

        void stop();
        [[nodiscard]] bool isRunning() const noexcept;
        [[nodiscard]] double currentLatencyMs(const VoiceFXParams &params) const noexcept;
        [[nodiscard]] std::string activeCaptureName() const;
        [[nodiscard]] std::string activePlaybackName() const;

    private:
        struct Impl;
        Impl *impl_ = nullptr;
    };

} // namespace dawn
