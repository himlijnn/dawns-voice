// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/dsp_modules.hpp"

namespace dawn
{

    enum class AudioExportFormat
    {
        Source, // Keep source file's format (wav/mp3/ogg/flac; fallback wav)
        Wav,
        Mp3,
        Ogg,
        Flac
    };

    inline AudioExportFormat parseExportFormat(std::string_view code) noexcept
    {
        if (code == "wav")
            return AudioExportFormat::Wav;
        if (code == "mp3")
            return AudioExportFormat::Mp3;
        if (code == "ogg")
            return AudioExportFormat::Ogg;
        if (code == "flac")
            return AudioExportFormat::Flac;
        return AudioExportFormat::Source;
    }

    inline const char *exportFormatCode(AudioExportFormat fmt) noexcept
    {
        switch (fmt)
        {
        case AudioExportFormat::Wav:
            return "wav";
        case AudioExportFormat::Mp3:
            return "mp3";
        case AudioExportFormat::Ogg:
            return "ogg";
        case AudioExportFormat::Flac:
            return "flac";
        case AudioExportFormat::Source:
        default:
            return "source";
        }
    }

    inline AudioExportFormat resolveExportFormat(AudioExportFormat requested, std::string_view inputPath) noexcept
    {
        if (requested != AudioExportFormat::Source)
            return requested;
        const size_t dot = inputPath.find_last_of('.');
        if (dot == std::string_view::npos)
            return AudioExportFormat::Wav;
        std::string ext(inputPath.substr(dot + 1));
        for (char &c : ext)
        {
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        }
        if (ext == "mp3")
            return AudioExportFormat::Mp3;
        if (ext == "ogg")
            return AudioExportFormat::Ogg;
        if (ext == "flac")
            return AudioExportFormat::Flac;
        return AudioExportFormat::Wav;
    }

    inline const char *exportFormatExtension(AudioExportFormat resolved) noexcept
    {
        switch (resolved)
        {
        case AudioExportFormat::Mp3:
            return ".mp3";
        case AudioExportFormat::Ogg:
            return ".ogg";
        case AudioExportFormat::Flac:
            return ".flac";
        case AudioExportFormat::Wav:
        case AudioExportFormat::Source:
        default:
            return ".wav";
        }
    }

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

    // Offline audio file processor (WAV / MP3 / OGG / FLAC input -> WAV / MP3 / OGG / FLAC stereo output).
    OfflineResult processWavOffline(const std::string &inPath,
                                    const std::string &outPath,
                                    const VoiceFXParams &params,
                                    int blockSize = 256,
                                    float stftWindowMs = 50.0f,
                                    const std::atomic<bool> *cancelFlag = nullptr,
                                    AudioExportFormat format = AudioExportFormat::Wav);

    // Low-latency warm one-shot audio player for multi-output playback (e.g. About dialog easter egg).
    class OneShotAudioPlayer
    {
    public:
        OneShotAudioPlayer();
        ~OneShotAudioPlayer();

        OneShotAudioPlayer(const OneShotAudioPlayer &) = delete;
        OneShotAudioPlayer &operator=(const OneShotAudioPlayer &) = delete;

        void prepare(const void *encodedData, size_t size, const std::vector<int> &playbackDevIndices);
        void trigger();
        [[nodiscard]] bool isPlaying() const noexcept;
        void shutdown();

    private:
        struct Impl;
        std::shared_ptr<Impl> impl_;
    };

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
                   float stftWindowMs,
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
