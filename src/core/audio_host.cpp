// SPDX-License-Identifier: MPL-2.0
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "core/audio_host.hpp"

#include <FLAC/stream_encoder.h>
#include <ogg/ogg.h>
#include <vorbis/vorbisenc.h>
#include "shine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <thread>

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

    namespace
    {

        std::filesystem::path pathFromUtf8(const std::string &s)
        {
            return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t *>(s.data()), s.size()));
        }

        FILE *fopenUtf8(const std::string &path, const char *mode)
        {
#ifdef _WIN32
            const std::wstring wpath = pathFromUtf8(path).wstring();
            std::wstring wmode;
            for (const char *p = mode; *p; ++p)
                wmode.push_back(static_cast<wchar_t>(*p));
            return _wfopen(wpath.c_str(), wmode.c_str());
#else
            return std::fopen(path.c_str(), mode);
#endif
        }

        ma_result decoderInitUtf8(const std::string &path, const ma_decoder_config *cfg, ma_decoder *dec)
        {
#ifdef _WIN32
            return ma_decoder_init_file_w(pathFromUtf8(path).c_str(), cfg, dec);
#else
            return ma_decoder_init_file(path.c_str(), cfg, dec);
#endif
        }

        ma_result encoderInitUtf8(const std::string &path, const ma_encoder_config *cfg, ma_encoder *enc)
        {
#ifdef _WIN32
            return ma_encoder_init_file_w(pathFromUtf8(path).c_str(), cfg, enc);
#else
            return ma_encoder_init_file(path.c_str(), cfg, enc);
#endif
        }

        class StereoAudioWriter
        {
        public:
            ~StereoAudioWriter() { close(true); }

            bool open(const std::string &outPath, AudioExportFormat fmt, int sampleRate, std::string &errOut)
            {
                fmt_ = (fmt == AudioExportFormat::Source) ? AudioExportFormat::Wav : fmt;
                fs_ = sampleRate;

                switch (fmt_)
                {
                case AudioExportFormat::Wav:
                {
                    ma_encoder_config cfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_s16, 2, static_cast<ma_uint32>(fs_));
                    if (encoderInitUtf8(outPath, &cfg, &wavEnc_) != MA_SUCCESS)
                    {
                        errOut = "Failed to create output WAV: " + outPath;
                        return false;
                    }
                    wavInit_ = true;
                    return true;
                }
                case AudioExportFormat::Mp3:
                {
                    fp_ = fopenUtf8(outPath, "wb");
                    if (!fp_)
                    {
                        errOut = "Failed to create output MP3: " + outPath;
                        return false;
                    }
                    shine_config_t cfg{};
                    shine_set_config_mpeg_defaults(&cfg.mpeg);
                    cfg.wave.channels = 2;
                    cfg.wave.samplerate = fs_;
                    cfg.mpeg.mode = SHINE_JOINT_STEREO;
                    cfg.mpeg.bitrate = 192;
                    cfg.mpeg.quality = SHINE_QUALITY_MAX;
                    if (shine_check_config(cfg.wave.samplerate, cfg.mpeg.bitrate) < 0)
                    {
                        std::fclose(fp_);
                        fp_ = nullptr;
                        errOut = "Unsupported MP3 sample rate: " + std::to_string(fs_);
                        return false;
                    }
                    shine_ = shine_initialise(&cfg);
                    if (!shine_)
                    {
                        std::fclose(fp_);
                        fp_ = nullptr;
                        errOut = "Failed to initialize Shine MP3 encoder.";
                        return false;
                    }
                    mp3SamplesPerPass_ = shine_samples_per_pass(shine_);
                    mp3Pending_.reserve(static_cast<size_t>(mp3SamplesPerPass_) * 4);
                    return true;
                }
                case AudioExportFormat::Ogg:
                {
                    fp_ = fopenUtf8(outPath, "wb");
                    if (!fp_)
                    {
                        errOut = "Failed to create output OGG: " + outPath;
                        return false;
                    }
                    vorbis_info_init(&vi_);
                    if (vorbis_encode_init_vbr(&vi_, 2, static_cast<long>(fs_), 0.6f) != 0)
                    {
                        vorbis_info_clear(&vi_);
                        std::fclose(fp_);
                        fp_ = nullptr;
                        errOut = "Failed to initialize Vorbis encoder.";
                        return false;
                    }
                    vorbis_comment_init(&vc_);
                    vorbis_comment_add_tag(&vc_, "ENCODER", "Dawn's Voice");
                    vorbis_analysis_init(&vd_, &vi_);
                    vorbis_block_init(&vd_, &vb_);
                    ogg_stream_init(&os_, 0x4441574E);
                    oggInit_ = true;

                    ogg_packet hdr{}, hdrComm{}, hdrCode{};
                    vorbis_analysis_headerout(&vd_, &vc_, &hdr, &hdrComm, &hdrCode);
                    ogg_stream_packetin(&os_, &hdr);
                    ogg_stream_packetin(&os_, &hdrComm);
                    ogg_stream_packetin(&os_, &hdrCode);
                    ogg_page og{};
                    while (ogg_stream_flush(&os_, &og) != 0)
                    {
                        std::fwrite(og.header, 1, static_cast<size_t>(og.header_len), fp_);
                        std::fwrite(og.body, 1, static_cast<size_t>(og.body_len), fp_);
                    }
                    return true;
                }
                case AudioExportFormat::Flac:
                {
                    FILE *fp = fopenUtf8(outPath, "wb");
                    if (!fp)
                    {
                        errOut = "Failed to create output FLAC: " + outPath;
                        return false;
                    }
                    flacEnc_ = FLAC__stream_encoder_new();
                    if (!flacEnc_)
                    {
                        std::fclose(fp);
                        errOut = "Failed to allocate FLAC encoder.";
                        return false;
                    }
                    FLAC__stream_encoder_set_verify(flacEnc_, false);
                    FLAC__stream_encoder_set_compression_level(flacEnc_, 5);
                    FLAC__stream_encoder_set_channels(flacEnc_, 2);
                    FLAC__stream_encoder_set_bits_per_sample(flacEnc_, 16);
                    FLAC__stream_encoder_set_sample_rate(flacEnc_, static_cast<uint32_t>(fs_));
                    if (FLAC__stream_encoder_init_FILE(flacEnc_, fp, nullptr, nullptr) != FLAC__STREAM_ENCODER_INIT_STATUS_OK)
                    {
                        FLAC__stream_encoder_delete(flacEnc_);
                        flacEnc_ = nullptr;
                        std::fclose(fp);
                        errOut = "Failed to initialize FLAC encoder: " + outPath;
                        return false;
                    }
                    flacInit_ = true;
                    return true;
                }
                default:
                    return false;
                }
            }

            void writeStereoFrames(const float *src, int frames)
            {
                if (frames <= 0)
                    return;

                switch (fmt_)
                {
                case AudioExportFormat::Wav:
                {
                    const int samples = frames * 2;
                    pcm16_.resize(static_cast<size_t>(samples));
                    for (int i = 0; i < samples; ++i)
                    {
                        const float c = std::clamp(src[i], -1.0f, 1.0f);
                        pcm16_[static_cast<size_t>(i)] = static_cast<int16_t>(std::lrintf(c * 32767.0f));
                    }
                    ma_encoder_write_pcm_frames(&wavEnc_, pcm16_.data(), static_cast<ma_uint64>(frames), nullptr);
                    break;
                }
                case AudioExportFormat::Mp3:
                {
                    const int samples = frames * 2;
                    const size_t oldSz = mp3Pending_.size();
                    mp3Pending_.resize(oldSz + static_cast<size_t>(samples));
                    for (int i = 0; i < samples; ++i)
                    {
                        const float c = std::clamp(src[i], -1.0f, 1.0f);
                        mp3Pending_[oldSz + static_cast<size_t>(i)] = static_cast<int16_t>(std::lrintf(c * 32767.0f));
                    }
                    const size_t chunkSamples = static_cast<size_t>(mp3SamplesPerPass_) * 2;
                    size_t offset = 0;
                    while (mp3Pending_.size() - offset >= chunkSamples)
                    {
                        int written = 0;
                        unsigned char *data = shine_encode_buffer_interleaved(shine_, mp3Pending_.data() + offset, &written);
                        if (written > 0 && data)
                            std::fwrite(data, 1, static_cast<size_t>(written), fp_);
                        offset += chunkSamples;
                    }
                    if (offset > 0)
                    {
                        mp3Pending_.erase(mp3Pending_.begin(), mp3Pending_.begin() + static_cast<ptrdiff_t>(offset));
                    }
                    break;
                }
                case AudioExportFormat::Ogg:
                {
                    float **buf = vorbis_analysis_buffer(&vd_, frames);
                    for (int i = 0; i < frames; ++i)
                    {
                        buf[0][i] = std::clamp(src[i * 2], -1.0f, 1.0f);
                        buf[1][i] = std::clamp(src[i * 2 + 1], -1.0f, 1.0f);
                    }
                    vorbis_analysis_wrote(&vd_, frames);
                    drainOgg();
                    break;
                }
                case AudioExportFormat::Flac:
                {
                    const int samples = frames * 2;
                    pcm32_.resize(static_cast<size_t>(samples));
                    for (int i = 0; i < samples; ++i)
                    {
                        const float c = std::clamp(src[i], -1.0f, 1.0f);
                        pcm32_[static_cast<size_t>(i)] = static_cast<FLAC__int32>(std::lrintf(c * 32767.0f));
                    }
                    FLAC__stream_encoder_process_interleaved(flacEnc_, pcm32_.data(), static_cast<uint32_t>(frames));
                    break;
                }
                default:
                    break;
                }
            }

            void close(bool aborting = false)
            {
                if (wavInit_)
                {
                    ma_encoder_uninit(&wavEnc_);
                    wavInit_ = false;
                }
                if (shine_)
                {
                    if (!aborting && fp_)
                    {
                        const size_t chunkSamples = static_cast<size_t>(mp3SamplesPerPass_) * 2;
                        if (!mp3Pending_.empty())
                        {
                            mp3Pending_.resize(chunkSamples, 0);
                            int written = 0;
                            unsigned char *data = shine_encode_buffer_interleaved(shine_, mp3Pending_.data(), &written);
                            if (written > 0 && data)
                                std::fwrite(data, 1, static_cast<size_t>(written), fp_);
                            mp3Pending_.clear();
                        }
                        int flushed = 0;
                        unsigned char *tail = shine_flush(shine_, &flushed);
                        if (flushed > 0 && tail)
                            std::fwrite(tail, 1, static_cast<size_t>(flushed), fp_);
                    }
                    shine_close(shine_);
                    shine_ = nullptr;
                }
                if (oggInit_)
                {
                    if (!aborting && fp_)
                    {
                        vorbis_analysis_wrote(&vd_, 0);
                        drainOgg();
                        ogg_page og{};
                        while (ogg_stream_flush(&os_, &og) != 0)
                        {
                            std::fwrite(og.header, 1, static_cast<size_t>(og.header_len), fp_);
                            std::fwrite(og.body, 1, static_cast<size_t>(og.body_len), fp_);
                        }
                    }
                    ogg_stream_clear(&os_);
                    vorbis_block_clear(&vb_);
                    vorbis_dsp_clear(&vd_);
                    vorbis_comment_clear(&vc_);
                    vorbis_info_clear(&vi_);
                    oggInit_ = false;
                }
                if (flacInit_ && flacEnc_)
                {
                    FLAC__stream_encoder_finish(flacEnc_);
                    FLAC__stream_encoder_delete(flacEnc_);
                    flacEnc_ = nullptr;
                    flacInit_ = false;
                }
                if (fp_)
                {
                    std::fclose(fp_);
                    fp_ = nullptr;
                }
            }

        private:
            void drainOgg()
            {
                while (vorbis_analysis_blockout(&vd_, &vb_) == 1)
                {
                    vorbis_analysis(&vb_, nullptr);
                    vorbis_bitrate_addblock(&vb_);
                    ogg_packet op{};
                    while (vorbis_bitrate_flushpacket(&vd_, &op) != 0)
                    {
                        ogg_stream_packetin(&os_, &op);
                        ogg_page og{};
                        while (ogg_stream_pageout(&os_, &og) != 0)
                        {
                            std::fwrite(og.header, 1, static_cast<size_t>(og.header_len), fp_);
                            std::fwrite(og.body, 1, static_cast<size_t>(og.body_len), fp_);
                        }
                    }
                }
            }

            AudioExportFormat fmt_ = AudioExportFormat::Wav;
            int fs_ = 48000;
            FILE *fp_ = nullptr;

            ma_encoder wavEnc_{};
            bool wavInit_ = false;

            shine_t shine_ = nullptr;
            int mp3SamplesPerPass_ = 1152;
            std::vector<int16_t> mp3Pending_;

            ogg_stream_state os_{};
            vorbis_info vi_{};
            vorbis_comment vc_{};
            vorbis_dsp_state vd_{};
            vorbis_block vb_{};
            bool oggInit_ = false;

            FLAC__StreamEncoder *flacEnc_ = nullptr;
            bool flacInit_ = false;

            std::vector<int16_t> pcm16_;
            std::vector<FLAC__int32> pcm32_;
        };

    } // namespace

    OfflineResult processWavOffline(const std::string &inPath,
                                    const std::string &outPath,
                                    const VoiceFXParams &params,
                                    int blockSize,
                                    float stftWindowMs,
                                    const std::atomic<bool> *cancelFlag,
                                    AudioExportFormat format)
    {
        OfflineResult res;
        const AudioExportFormat resolvedFmt = resolveExportFormat(format, inPath);

        ma_decoder_config decCfg = ma_decoder_config_init(ma_format_f32, 1, 0);
        ma_decoder decoder;
        if (decoderInitUtf8(inPath, &decCfg, &decoder) != MA_SUCCESS)
        {
            res.error = "Failed to open input audio: " + inPath;
            return res;
        }

        ma_uint32 fs = decoder.outputSampleRate;
        if (resolvedFmt == AudioExportFormat::Mp3 && shine_find_samplerate_index(static_cast<int>(fs)) < 0)
        {
            // Resample non-MPEG sample rates (e.g. 96 kHz) cleanly to 48 kHz for MP3 encoding
            ma_decoder_uninit(&decoder);
            decCfg = ma_decoder_config_init(ma_format_f32, 1, 48000);
            if (decoderInitUtf8(inPath, &decCfg, &decoder) != MA_SUCCESS)
            {
                res.error = "Failed to open input audio for MP3 resampling: " + inPath;
                return res;
            }
            fs = decoder.outputSampleRate;
        }

        DawnVoiceEngine engine;
        engine.prepare(static_cast<double>(fs), blockSize, stftWindowMs);

        StereoAudioWriter writer;
        if (!writer.open(outPath, resolvedFmt, static_cast<int>(fs), res.error))
        {
            ma_decoder_uninit(&decoder);
            return res;
        }

        std::vector<float> inBuf(blockSize, 0.0f);
        std::vector<float> outBuf(blockSize * 2, 0.0f);

        const int latency = engine.totalLatencySamples(params);
        int toDiscard = latency;
        ma_uint64 totalFramesIn = 0;
        bool cancelled = false;

        const auto t0 = std::chrono::steady_clock::now();

        while (true)
        {
            if (cancelFlag && cancelFlag->load(std::memory_order_relaxed))
            {
                cancelled = true;
                break;
            }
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
                writer.writeStereoFrames(outBuf.data() + toDiscard * 2, n - toDiscard);
                toDiscard = 0;
            }
            else
            {
                writer.writeStereoFrames(outBuf.data(), n);
            }
        }

        if (!cancelled)
        {
            int remaining = latency;
            std::ranges::fill(inBuf, 0.0f);
            while (remaining > 0)
            {
                if (cancelFlag && cancelFlag->load(std::memory_order_relaxed))
                {
                    cancelled = true;
                    break;
                }
                const int chunk = std::min(remaining, blockSize);
                engine.processBlockInterleaved(inBuf.data(), outBuf.data(), chunk, params);
                writer.writeStereoFrames(outBuf.data(), chunk);
                remaining -= chunk;
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        writer.close(cancelled);
        ma_decoder_uninit(&decoder);

        if (cancelled)
        {
            std::error_code ec;
            std::filesystem::remove(pathFromUtf8(outPath), ec);
            res.error = "Cancelled";
            return res;
        }

        res.ok = true;
        res.sampleRate = static_cast<int>(fs);
        res.audioSeconds = static_cast<double>(totalFramesIn) / static_cast<double>(fs);
        res.elapsedSeconds = std::chrono::duration<double>(t1 - t0).count();
        res.latencySamples = latency;
        res.latencyMs = engine.totalLatencyMs(params);
        return res;
    }

    struct OneShotAudioPlayer::Impl
    {
        struct Slot
        {
            std::shared_ptr<std::vector<float>> samples;
            std::atomic<size_t> cursorFrames{0};
            std::atomic<bool> active{false};
            ma_device device{};
            bool init = false;

            static void onData(ma_device *pDev, void *pOut, const void *, ma_uint32 frameCount) noexcept
            {
                auto *slot = static_cast<Slot *>(pDev->pUserData);
                auto *out = static_cast<float *>(pOut);
                if (!slot || !slot->samples || !slot->active.load(std::memory_order_acquire))
                {
                    std::memset(out, 0, frameCount * 2 * sizeof(float));
                    return;
                }
                const size_t totalFrames = slot->samples->size() / 2;
                const size_t pos = slot->cursorFrames.load(std::memory_order_relaxed);
                if (pos >= totalFrames)
                {
                    std::memset(out, 0, frameCount * 2 * sizeof(float));
                    slot->active.store(false, std::memory_order_release);
                    return;
                }
                const size_t avail = std::min<size_t>(frameCount, totalFrames - pos);
                std::memcpy(out, slot->samples->data() + pos * 2, avail * 2 * sizeof(float));
                if (avail < frameCount)
                {
                    std::memset(out + avail * 2, 0, (frameCount - avail) * 2 * sizeof(float));
                    slot->active.store(false, std::memory_order_release);
                }
                slot->cursorFrames.store(pos + avail, std::memory_order_relaxed);
            }
        };

        ma_context ctx{};
        bool ctxInit = false;
        std::shared_ptr<std::vector<float>> pcm;
        std::vector<std::unique_ptr<Slot>> slots;
        std::atomic<bool> ready{false};
        std::atomic<bool> pendingTrigger{false};
        std::atomic<bool> stopRequested{false};
        std::thread initThread;

        void startSlots() noexcept
        {
            for (auto &s : slots)
            {
                s->cursorFrames.store(0, std::memory_order_relaxed);
                s->active.store(true, std::memory_order_release);
            }
        }

        void closeAll()
        {
            stopRequested.store(true, std::memory_order_release);
            if (initThread.joinable())
                initThread.join();
            ready.store(false, std::memory_order_release);
            pendingTrigger.store(false, std::memory_order_release);
            for (auto &s : slots)
            {
                s->active.store(false, std::memory_order_release);
                if (s->init)
                {
                    ma_device_uninit(&s->device);
                    s->init = false;
                }
            }
            slots.clear();
            if (ctxInit)
            {
                ma_context_uninit(&ctx);
                ctxInit = false;
            }
        }

        ~Impl() { closeAll(); }
    };

    OneShotAudioPlayer::OneShotAudioPlayer() : impl_(std::make_shared<Impl>()) {}
    OneShotAudioPlayer::~OneShotAudioPlayer() { shutdown(); }

    void OneShotAudioPlayer::prepare(const void *encodedData, size_t size, const std::vector<int> &playbackDevIndices)
    {
        if (!impl_ || !encodedData || size == 0)
            return;
        impl_->closeAll();
        impl_->stopRequested.store(false, std::memory_order_release);

        ma_decoder_config decCfg = ma_decoder_config_init(ma_format_f32, 2, 48000);
        ma_decoder decoder;
        if (ma_decoder_init_memory(encodedData, size, &decCfg, &decoder) != MA_SUCCESS)
            return;

        auto pcm = std::make_shared<std::vector<float>>();
        std::vector<float> chunk(4096 * 2);
        while (true)
        {
            ma_uint64 framesRead = 0;
            ma_decoder_read_pcm_frames(&decoder, chunk.data(), 4096, &framesRead);
            if (framesRead == 0)
                break;
            pcm->insert(pcm->end(), chunk.begin(), chunk.begin() + static_cast<ptrdiff_t>(framesRead * 2));
        }
        ma_decoder_uninit(&decoder);
        if (pcm->empty())
            return;
        impl_->pcm = pcm;

        std::vector<int> targets;
        for (int idx : playbackDevIndices)
        {
            if (std::find(targets.begin(), targets.end(), idx) == targets.end())
                targets.push_back(idx);
        }
        if (targets.empty())
            targets.push_back(-1);

        auto self = impl_;
        impl_->initThread = std::thread([self, pcm, targets = std::move(targets)]()
        {
            if (self->stopRequested.load(std::memory_order_acquire))
                return;
            if (ma_context_init(nullptr, 0, nullptr, &self->ctx) != MA_SUCCESS)
                return;
            self->ctxInit = true;

            ma_device_info *pPlay = nullptr;
            ma_uint32 playCount = 0;
            ma_context_get_devices(&self->ctx, &pPlay, &playCount, nullptr, nullptr);

            for (int devIdx : targets)
            {
                if (self->stopRequested.load(std::memory_order_acquire))
                    break;
                auto slot = std::make_unique<Impl::Slot>();
                slot->samples = pcm;

                ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
                cfg.sampleRate = 48000;
                cfg.periodSizeInFrames = 256;
                cfg.playback.format = ma_format_f32;
                cfg.playback.channels = 2;
                cfg.dataCallback = &Impl::Slot::onData;
                cfg.pUserData = slot.get();
                if (devIdx >= 0 && devIdx < static_cast<int>(playCount))
                    cfg.playback.pDeviceID = &pPlay[devIdx].id;

                if (ma_device_init(&self->ctx, &cfg, &slot->device) == MA_SUCCESS)
                {
                    slot->init = true;
                    if (ma_device_start(&slot->device) == MA_SUCCESS)
                    {
                        self->slots.push_back(std::move(slot));
                    }
                    else
                    {
                        ma_device_uninit(&slot->device);
                    }
                }
            }

            if (self->stopRequested.load(std::memory_order_acquire))
                return;

            self->ready.store(true, std::memory_order_release);
            if (self->pendingTrigger.exchange(false, std::memory_order_acq_rel))
            {
                self->startSlots();
            }
        });
    }

    void OneShotAudioPlayer::trigger()
    {
        if (!impl_)
            return;
        if (impl_->ready.load(std::memory_order_acquire))
        {
            impl_->startSlots();
        }
        else
        {
            impl_->pendingTrigger.store(true, std::memory_order_release);
        }
    }

    bool OneShotAudioPlayer::isPlaying() const noexcept
    {
        if (!impl_)
            return false;
        if (impl_->pendingTrigger.load(std::memory_order_acquire))
            return true;
        if (!impl_->ready.load(std::memory_order_acquire))
            return false;
        for (const auto &s : impl_->slots)
        {
            if (s->active.load(std::memory_order_acquire))
                return true;
        }
        return false;
    }

    void OneShotAudioPlayer::shutdown()
    {
        if (impl_)
            impl_->closeAll();
    }

    struct AuxOutput
    {
        ma_device device{};
        ma_pcm_rb rb{};
        bool devInit = false;
        bool rbInit = false;
        ma_uint32 maxBufferedFrames = 2048;
        std::string name;

        static void playbackCallback(ma_device *pDev, void *pOut, const void *, ma_uint32 frameCount) noexcept
        {
            auto *aux = static_cast<AuxOutput *>(pDev->pUserData);
            auto *dst = static_cast<float *>(pOut);
            if (!aux || !aux->rbInit || !dst)
            {
                if (dst)
                    std::memset(dst, 0, frameCount * 2 * sizeof(float));
                return;
            }

            ma_uint32 remaining = frameCount;
            float *writePtr = dst;
            while (remaining > 0)
            {
                ma_uint32 toRead = remaining;
                void *rbPtr = nullptr;
                if (ma_pcm_rb_acquire_read(&aux->rb, &toRead, &rbPtr) != MA_SUCCESS || toRead == 0)
                {
                    break;
                }
                std::memcpy(writePtr, rbPtr, toRead * 2 * sizeof(float));
                ma_pcm_rb_commit_read(&aux->rb, toRead);
                writePtr += toRead * 2;
                remaining -= toRead;
            }
            if (remaining > 0)
            {
                std::memset(writePtr, 0, remaining * 2 * sizeof(float));
            }
        }

        void pushFrames(const float *stereo, ma_uint32 frameCount) noexcept
        {
            if (!rbInit || !devInit)
                return;

            // Keep latency bounded if aux device clock drifts slower than primary
            const ma_uint32 avail = ma_pcm_rb_available_read(&rb);
            if (avail > maxBufferedFrames)
            {
                ma_uint32 drop = avail - (maxBufferedFrames / 2);
                void *unused = nullptr;
                if (ma_pcm_rb_acquire_read(&rb, &drop, &unused) == MA_SUCCESS && drop > 0)
                {
                    ma_pcm_rb_commit_read(&rb, drop);
                }
            }

            ma_uint32 remaining = frameCount;
            const float *src = stereo;
            while (remaining > 0)
            {
                ma_uint32 toWrite = remaining;
                void *rbPtr = nullptr;
                if (ma_pcm_rb_acquire_write(&rb, &toWrite, &rbPtr) != MA_SUCCESS || toWrite == 0)
                {
                    break;
                }
                std::memcpy(rbPtr, src, toWrite * 2 * sizeof(float));
                ma_pcm_rb_commit_write(&rb, toWrite);
                src += toWrite * 2;
                remaining -= toWrite;
            }
        }

        void close()
        {
            if (devInit)
            {
                ma_device_uninit(&device);
                devInit = false;
            }
            if (rbInit)
            {
                ma_pcm_rb_uninit(&rb);
                rbInit = false;
            }
        }

        ~AuxOutput() { close(); }
    };

    struct LiveAudioHost::Impl
    {
        ma_context ctx{};
        ma_device device{};
        bool ctxInit = false;
        bool devInit = false;
        bool running = false;

        std::vector<std::unique_ptr<AuxOutput>> auxOutputs;
        std::atomic<bool> auxActive{false};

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
            if (self->auxActive.load(std::memory_order_acquire))
            {
                for (auto &aux : self->auxOutputs)
                {
                    if (aux)
                        aux->pushFrames(outStereo, frameCount);
                }
            }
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
                              const std::vector<int> &playbackDevIndices,
                              int sampleRate,
                              int blockSize,
                              float stftWindowMs,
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

        impl_->engine.prepare(static_cast<double>(sampleRate), std::max(blockSize, 2048), stftWindowMs);
        impl_->params = &params;
        impl_->telemetry = &telemetry;

        const int primaryPlayIdx = playbackDevIndices.empty() ? -1 : playbackDevIndices.front();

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

        if (primaryPlayIdx >= 0 && primaryPlayIdx < static_cast<int>(playCount))
        {
            cfg.playback.pDeviceID = &pPlay[primaryPlayIdx].id;
            impl_->playName = pPlay[primaryPlayIdx].name;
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

        // Initialize any additional auxiliary playback outputs (deduplicated by resolved index)
        std::vector<int> openedPlayIndices;
        openedPlayIndices.push_back(primaryPlayIdx);

        const ma_uint32 rbCap = static_cast<ma_uint32>(std::max(blockSize * 16, 4096));
        const ma_uint32 maxBuf = static_cast<ma_uint32>(std::max(blockSize * 6, 1536));

        for (size_t i = 1; i < playbackDevIndices.size(); ++i)
        {
            const int idx = playbackDevIndices[i];
            if (std::find(openedPlayIndices.begin(), openedPlayIndices.end(), idx) != openedPlayIndices.end())
                continue;
            openedPlayIndices.push_back(idx);

            auto aux = std::make_unique<AuxOutput>();
            aux->maxBufferedFrames = maxBuf;
            if (ma_pcm_rb_init(ma_format_f32, 2, rbCap, nullptr, nullptr, &aux->rb) != MA_SUCCESS)
                continue;
            aux->rbInit = true;

            ma_device_config auxCfg = ma_device_config_init(ma_device_type_playback);
            auxCfg.sampleRate = static_cast<ma_uint32>(sampleRate);
            auxCfg.periodSizeInFrames = static_cast<ma_uint32>(blockSize);
            auxCfg.playback.format = ma_format_f32;
            auxCfg.playback.channels = 2;
            auxCfg.dataCallback = &AuxOutput::playbackCallback;
            auxCfg.pUserData = aux.get();

            if (idx >= 0 && idx < static_cast<int>(playCount))
            {
                auxCfg.playback.pDeviceID = &pPlay[idx].id;
                aux->name = pPlay[idx].name;
            }
            else
            {
                aux->name = "System Default";
            }

            if (ma_device_init(&impl_->ctx, &auxCfg, &aux->device) != MA_SUCCESS)
            {
                aux->close();
                continue;
            }
            aux->devInit = true;

            if (ma_device_start(&aux->device) != MA_SUCCESS)
            {
                aux->close();
                continue;
            }

            impl_->playName += " + " + aux->name;
            impl_->auxOutputs.push_back(std::move(aux));
        }

        impl_->auxActive.store(!impl_->auxOutputs.empty(), std::memory_order_release);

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
        impl_->auxActive.store(false, std::memory_order_release);
        if (impl_->devInit)
        {
            ma_device_uninit(&impl_->device);
            impl_->devInit = false;
        }
        impl_->auxOutputs.clear();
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
