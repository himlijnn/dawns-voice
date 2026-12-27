// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "core/voice_fx_params.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dawn
{

    inline constexpr const char *kDefaultPresetName = "Dawn Hisomeru";

    struct AppPreferences
    {
        std::string language;         // "zh_CN" or "en"
        std::string theme = "system"; // "system", "light", or "dark"
        std::string lastPreset = kDefaultPresetName;
        int captureDeviceIndex = -1;
        int playbackDeviceIndex = -1;
        std::vector<int> extraPlaybackDeviceIndices;
        float stftWindowMs = 50.0f;
        std::string batchOutputDir;
        std::string batchOutputFormat = "source"; // "source", "wav", "mp3", "ogg", "flac"
        int windowWidth = 560;
        int windowHeight = 560;
        bool minimizeToTray = true;

        // Customizable keyboard shortcuts (empty by default; user binds in Shortcuts tab)
        std::string hkToggleLive = "";
        std::string hkToggleBypass = "";
        std::string hkNextPreset = "";
        std::string hkPrevPreset = "";
        std::string hkRefreshDevices = "";

        void resetShortcuts()
        {
            hkToggleLive.clear();
            hkToggleBypass.clear();
            hkNextPreset.clear();
            hkPrevPreset.clear();
            hkRefreshDevices.clear();
        }
    };

    namespace detail
    {

        inline std::string detectSystemLanguage()
        {
#ifdef _WIN32
            const LANGID lang = GetUserDefaultUILanguage();
            if ((lang & 0x3FF) == LANG_CHINESE)
                return "zh_CN";
            return "en";
#else
            if (const char *env = std::getenv("LANG"))
            {
                const std::string_view sv(env);
                if (sv.find("zh") != std::string_view::npos)
                    return "zh_CN";
            }
            return "en";
#endif
        }

        inline std::string jsonEscape(std::string_view s)
        {
            std::string out;
            out.reserve(s.size() + 8);
            for (unsigned char c : s)
            {
                switch (c)
                {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    out.push_back(static_cast<char>(c));
                    break;
                }
            }
            return out;
        }

        inline std::string fmtFloat(float v)
        {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(v));
            // Trim trailing zeros cleanly while keeping at least one decimal digit
            std::string s(buf);
            if (s.find('.') != std::string::npos)
            {
                while (s.size() > 2 && s.back() == '0' && s[s.size() - 2] != '.')
                {
                    s.pop_back();
                }
            }
            return s;
        }

        // Minimal exception-free flat JSON object parser (supports strings, numbers, bools).
        using JsonMap = std::map<std::string, std::string>;

        inline JsonMap parseFlatJsonObject(std::string_view text)
        {
            JsonMap kv;
            size_t i = 0;
            const size_t n = text.size();

            // Strip optional UTF-8 BOM (EF BB BF) if edited by Windows Notepad / PowerShell
            if (n >= 3 &&
                static_cast<unsigned char>(text[0]) == 0xEF &&
                static_cast<unsigned char>(text[1]) == 0xBB &&
                static_cast<unsigned char>(text[2]) == 0xBF)
            {
                i = 3;
            }

            auto skipWs = [&]()
            {
                while (i < n && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n'))
                    ++i;
            };

            auto parseStr = [&]() -> std::string
            {
                std::string out;
                if (i >= n || text[i] != '"')
                    return out;
                ++i;
                while (i < n && text[i] != '"')
                {
                    if (text[i] == '\\' && i + 1 < n)
                    {
                        ++i;
                        switch (text[i])
                        {
                        case '"':
                            out.push_back('"');
                            break;
                        case '\\':
                            out.push_back('\\');
                            break;
                        case 'n':
                            out.push_back('\n');
                            break;
                        case 'r':
                            out.push_back('\r');
                            break;
                        case 't':
                            out.push_back('\t');
                            break;
                        default:
                            out.push_back(text[i]);
                            break;
                        }
                    }
                    else
                    {
                        out.push_back(text[i]);
                    }
                    ++i;
                }
                if (i < n && text[i] == '"')
                    ++i;
                return out;
            };

            skipWs();
            if (i >= n || text[i] != '{')
                return kv;
            ++i;

            while (i < n)
            {
                skipWs();
                if (i >= n || text[i] == '}')
                    break;
                if (text[i] == ',')
                {
                    ++i;
                    continue;
                }
                if (text[i] != '"')
                {
                    ++i;
                    continue;
                }

                std::string key = parseStr();
                skipWs();
                if (i >= n || text[i] != ':')
                    break;
                ++i;
                skipWs();

                std::string val;
                if (i < n && text[i] == '"')
                {
                    val = parseStr();
                }
                else
                {
                    const size_t start = i;
                    while (i < n && text[i] != ',' && text[i] != '}' &&
                           text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n')
                    {
                        ++i;
                    }
                    val = std::string(text.substr(start, i - start));
                }
                kv[std::move(key)] = std::move(val);
            }
            return kv;
        }

        inline bool readBool(const JsonMap &m, const std::string &k, bool fallback) noexcept
        {
            const auto it = m.find(k);
            if (it == m.end())
                return fallback;
            return it->second == "true" || it->second == "1";
        }

        inline float readFloat(const JsonMap &m, const std::string &k, float fallback) noexcept
        {
            const auto it = m.find(k);
            if (it == m.end() || it->second.empty())
                return fallback;
            char *end = nullptr;
            const float v = std::strtof(it->second.c_str(), &end);
            return (end != it->second.c_str() && std::isfinite(v)) ? v : fallback;
        }

        inline int readInt(const JsonMap &m, const std::string &k, int fallback) noexcept
        {
            const auto it = m.find(k);
            if (it == m.end() || it->second.empty())
                return fallback;
            int v = fallback;
            auto [ptr, ec] = std::from_chars(it->second.data(), it->second.data() + it->second.size(), v);
            return (ec == std::errc{}) ? v : fallback;
        }

        inline std::string readString(const JsonMap &m, const std::string &k, const std::string &fallback)
        {
            const auto it = m.find(k);
            return (it != m.end() && !it->second.empty()) ? it->second : fallback;
        }

        inline std::string readStringAllowEmpty(const JsonMap &m, const std::string &k, const std::string &fallback)
        {
            const auto it = m.find(k);
            return (it != m.end()) ? it->second : fallback;
        }

        inline std::string sanitizePresetName(std::string_view raw)
        {
            std::string s;
            for (char c : raw)
            {
                if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
                    c == '"' || c == '<' || c == '>' || c == '|')
                {
                    continue;
                }
                s.push_back(c);
            }
            while (!s.empty() && (s.front() == ' ' || s.front() == '.'))
                s.erase(s.begin());
            while (!s.empty() && (s.back() == ' ' || s.back() == '.'))
                s.pop_back();
            return s;
        }

    } // namespace detail

    class ConfigStore
    {
    public:
        static std::filesystem::path appDataDir()
        {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::path base;
#ifdef _WIN32
            if (const char *appdata = std::getenv("APPDATA"); appdata && appdata[0] != '\0')
            {
                base = fs::path(appdata) / "DawnsVoice";
            }
            else if (const char *profile = std::getenv("USERPROFILE"); profile && profile[0] != '\0')
            {
                base = fs::path(profile) / "AppData" / "Roaming" / "DawnsVoice";
            }
            else
            {
                base = fs::current_path(ec) / "DawnsVoiceData";
            }
#elif defined(__APPLE__)
            if (const char *home = std::getenv("HOME"); home && home[0] != '\0')
            {
                base = fs::path(home) / "Library" / "Application Support" / "DawnsVoice";
            }
            else
            {
                base = fs::current_path(ec) / "DawnsVoiceData";
            }
#else
            if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && xdg[0] != '\0')
            {
                base = fs::path(xdg) / "dawns-voice";
            }
            else if (const char *home = std::getenv("HOME"); home && home[0] != '\0')
            {
                base = fs::path(home) / ".config" / "dawns-voice";
            }
            else
            {
                base = fs::current_path(ec) / "DawnsVoiceData";
            }
#endif
            fs::create_directories(base / "presets", ec);
            return base;
        }

        static std::filesystem::path preferencesPath()
        {
            return appDataDir() / "preferences.json";
        }

        static std::filesystem::path presetsDir()
        {
            return appDataDir() / "presets";
        }

        static std::filesystem::path presetPath(std::string_view name)
        {
            const std::string safe = detail::sanitizePresetName(name);
            return presetsDir() / (safe.empty() ? std::string(kDefaultPresetName) + ".json" : safe + ".json");
        }

        static void ensureDefaultPreset()
        {
            const auto p = presetPath(kDefaultPresetName);
            std::error_code ec;
            if (!std::filesystem::exists(p, ec))
            {
                VoiceFXParams def;
                def.resetDefaults();
                savePreset(kDefaultPresetName, def);
            }
        }

        static AppPreferences loadPreferences()
        {
            ensureDefaultPreset();
            AppPreferences prefs;
            prefs.language = detail::detectSystemLanguage();

            std::ifstream ifs(preferencesPath(), std::ios::binary);
            if (!ifs)
            {
                savePreferences(prefs);
                return prefs;
            }
            std::ostringstream oss;
            oss << ifs.rdbuf();
            const auto kv = detail::parseFlatJsonObject(oss.str());

            prefs.language = detail::readString(kv, "language", prefs.language);
            if (prefs.language != "zh_CN" && prefs.language != "en")
            {
                prefs.language = detail::detectSystemLanguage();
            }
            prefs.theme = detail::readString(kv, "theme", "system");
            if (prefs.theme != "system" && prefs.theme != "light" && prefs.theme != "dark")
            {
                prefs.theme = "system";
            }
            prefs.lastPreset = detail::readString(kv, "last_preset", kDefaultPresetName);
            prefs.captureDeviceIndex = detail::readInt(kv, "capture_device_index", -1);
            prefs.playbackDeviceIndex = detail::readInt(kv, "playback_device_index", -1);
            prefs.extraPlaybackDeviceIndices.clear();
            {
                const std::string extra = detail::readStringAllowEmpty(kv, "extra_playback_devices", "");
                std::istringstream iss(extra);
                std::string tok;
                while (std::getline(iss, tok, ','))
                {
                    if (tok.empty())
                        continue;
                    int idx = -1;
                    auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), idx);
                    if (ec == std::errc{})
                        prefs.extraPlaybackDeviceIndices.push_back(idx);
                }
            }
            const bool legacyLowLat = detail::readBool(kv, "low_latency", true);
            prefs.stftWindowMs = std::clamp(
                detail::readFloat(kv, "stft_window_ms", legacyLowLat ? 50.0f : 100.0f),
                25.0f, 120.0f);
            prefs.batchOutputDir = detail::readStringAllowEmpty(kv, "batch_output_dir", "");
            prefs.batchOutputFormat = detail::readString(kv, "batch_output_format", "source");
            prefs.windowWidth = std::clamp(detail::readInt(kv, "window_width", 560), 460, 4000);
            prefs.windowHeight = std::clamp(detail::readInt(kv, "window_height", 560), 420, 3000);
            prefs.minimizeToTray = detail::readBool(kv, "minimize_to_tray", true);

            prefs.hkToggleLive = detail::readStringAllowEmpty(kv, "hk_toggle_live", prefs.hkToggleLive);
            prefs.hkToggleBypass = detail::readStringAllowEmpty(kv, "hk_toggle_bypass", prefs.hkToggleBypass);
            prefs.hkNextPreset = detail::readStringAllowEmpty(kv, "hk_next_preset", prefs.hkNextPreset);
            prefs.hkPrevPreset = detail::readStringAllowEmpty(kv, "hk_prev_preset", prefs.hkPrevPreset);
            prefs.hkRefreshDevices = detail::readStringAllowEmpty(kv, "hk_refresh_devices", prefs.hkRefreshDevices);
            return prefs;
        }

        static bool savePreferences(const AppPreferences &prefs)
        {
            std::ofstream ofs(preferencesPath(), std::ios::binary | std::ios::trunc);
            if (!ofs)
                return false;
            std::string extraStr;
            for (size_t i = 0; i < prefs.extraPlaybackDeviceIndices.size(); ++i)
            {
                if (i > 0)
                    extraStr += ',';
                extraStr += std::to_string(prefs.extraPlaybackDeviceIndices[i]);
            }
            ofs << "{\n"
                << "  \"language\": \"" << detail::jsonEscape(prefs.language) << "\",\n"
                << "  \"theme\": \"" << detail::jsonEscape(prefs.theme) << "\",\n"
                << "  \"last_preset\": \"" << detail::jsonEscape(prefs.lastPreset) << "\",\n"
                << "  \"capture_device_index\": " << prefs.captureDeviceIndex << ",\n"
                << "  \"playback_device_index\": " << prefs.playbackDeviceIndex << ",\n"
                << "  \"extra_playback_devices\": \"" << extraStr << "\",\n"
                << "  \"stft_window_ms\": " << detail::fmtFloat(prefs.stftWindowMs) << ",\n"
                << "  \"batch_output_dir\": \"" << detail::jsonEscape(prefs.batchOutputDir) << "\",\n"
                << "  \"batch_output_format\": \"" << detail::jsonEscape(prefs.batchOutputFormat) << "\",\n"
                << "  \"window_width\": " << prefs.windowWidth << ",\n"
                << "  \"window_height\": " << prefs.windowHeight << ",\n"
                << "  \"minimize_to_tray\": " << (prefs.minimizeToTray ? "true" : "false") << ",\n"
                << "  \"hk_toggle_live\": \"" << detail::jsonEscape(prefs.hkToggleLive) << "\",\n"
                << "  \"hk_toggle_bypass\": \"" << detail::jsonEscape(prefs.hkToggleBypass) << "\",\n"
                << "  \"hk_next_preset\": \"" << detail::jsonEscape(prefs.hkNextPreset) << "\",\n"
                << "  \"hk_prev_preset\": \"" << detail::jsonEscape(prefs.hkPrevPreset) << "\",\n"
                << "  \"hk_refresh_devices\": \"" << detail::jsonEscape(prefs.hkRefreshDevices) << "\"\n"
                << "}\n";
            return ofs.good();
        }

        static std::vector<std::string> listPresets()
        {
            ensureDefaultPreset();
            std::vector<std::string> names;
            std::error_code ec;
            for (const auto &entry : std::filesystem::directory_iterator(presetsDir(), ec))
            {
                if (!entry.is_regular_file(ec))
                    continue;
                if (entry.path().extension() == ".json")
                {
                    names.push_back(entry.path().stem().string());
                }
            }
            std::ranges::sort(names);
            // Put default preset first
            auto it = std::ranges::find(names, std::string(kDefaultPresetName));
            if (it != names.end() && it != names.begin())
            {
                std::rotate(names.begin(), it, it + 1);
            }
            return names;
        }

        static bool savePreset(std::string_view name, const VoiceFXParams &p)
        {
            const std::string safe = detail::sanitizePresetName(name);
            if (safe.empty())
                return false;

            std::ofstream ofs(presetPath(safe), std::ios::binary | std::ios::trunc);
            if (!ofs)
                return false;

            auto b = [](const std::atomic<bool> &a)
            { return a.load(std::memory_order_relaxed) ? "true" : "false"; };
            auto f = [](const std::atomic<float> &a)
            { return detail::fmtFloat(a.load(std::memory_order_relaxed)); };

            ofs << "{\n"
                << "  \"name\": \"" << detail::jsonEscape(safe) << "\",\n"
                << "  \"input_pitch_offset_st\": " << f(p.inputPitchOffsetSt) << ",\n"
                << "  \"input_formant_offset_st\": " << f(p.inputFormantOffsetSt) << ",\n"
                << "  \"input_gain_db\": " << f(p.inputGainDb) << ",\n"
                << "  \"master_gain_db\": " << f(p.masterGainDb) << ",\n"
                << "  \"hpf_enabled\": " << b(p.hpfEnabled) << ",\n"
                << "  \"hpf_freq_hz\": " << f(p.hpfFreqHz) << ",\n"
                << "  \"rnnoise_enabled\": " << b(p.rnnoiseEnabled) << ",\n"
                << "  \"rnnoise_mix\": " << f(p.rnnoiseMix) << ",\n"
                << "  \"vad_gate_enabled\": " << b(p.vadGateEnabled) << ",\n"
                << "  \"vad_threshold\": " << f(p.vadThreshold) << ",\n"
                << "  \"vad_grace_ms\": " << f(p.vadGraceMs) << ",\n"
                << "  \"vad_lookahead_ms\": " << f(p.vadLookaheadMs) << ",\n"
                << "  \"gate_enabled\": " << b(p.gateEnabled) << ",\n"
                << "  \"gate_threshold_db\": " << f(p.gateThresholdDb) << ",\n"
                << "  \"gate_attack_ms\": " << f(p.gateAttackMs) << ",\n"
                << "  \"gate_hold_ms\": " << f(p.gateHoldMs) << ",\n"
                << "  \"gate_release_ms\": " << f(p.gateReleaseMs) << ",\n"
                << "  \"gate_hysteresis_db\": " << f(p.gateHysteresisDb) << ",\n"
                << "  \"pitch1_enabled\": " << b(p.pitch1Enabled) << ",\n"
                << "  \"pitch1_semitones\": " << f(p.pitch1Semitones) << ",\n"
                << "  \"pitch1_dry_db\": " << f(p.pitch1DryDb) << ",\n"
                << "  \"pitch1_wet_db\": " << f(p.pitch1WetDb) << ",\n"
                << "  \"pitch2_enabled\": " << b(p.pitch2Enabled) << ",\n"
                << "  \"pitch2_semitones\": " << f(p.pitch2Semitones) << ",\n"
                << "  \"pitch2_formant_semitones\": " << f(p.pitch2FormantSemitones) << ",\n"
                << "  \"pitch2_wet_db\": " << f(p.pitch2WetDb) << ",\n"
                << "  \"ott_enabled\": " << b(p.ottEnabled) << ",\n"
                << "  \"ott_depth\": " << f(p.ottDepth) << ",\n"
                << "  \"ott_time\": " << f(p.ottTime) << ",\n"
                << "  \"ott_upward\": " << f(p.ottUpward) << ",\n"
                << "  \"ott_downward\": " << f(p.ottDownward) << ",\n"
                << "  \"ott_in_gain_db\": " << f(p.ottInGainDb) << ",\n"
                << "  \"ott_out_gain_db\": " << f(p.ottOutGainDb) << ",\n"
                << "  \"bitcrush_enabled\": " << b(p.bitcrushEnabled) << ",\n"
                << "  \"bitcrush_sample_rate_hz\": " << f(p.bitcrushSampleRateHz) << ",\n"
                << "  \"bitcrush_quantize\": " << f(p.bitcrushQuantize) << ",\n"
                << "  \"bitcrush_bits\": " << f(p.bitcrushBits) << ",\n"
                << "  \"bitcrush_mix\": " << f(p.bitcrushMix) << ",\n"
                << "  \"reverb_enabled\": " << b(p.reverbEnabled) << ",\n"
                << "  \"reverb_mix\": " << f(p.reverbMix) << ",\n"
                << "  \"reverb_decay_s\": " << f(p.reverbDecayS) << ",\n"
                << "  \"reverb_predelay_ms\": " << f(p.reverbPredelayMs) << ",\n"
                << "  \"reverb_damping_hz\": " << f(p.reverbDampingHz) << ",\n"
                << "  \"reverb_lowcut_hz\": " << f(p.reverbLowcutHz) << ",\n"
                << "  \"delay_enabled\": " << b(p.delayEnabled) << ",\n"
                << "  \"delay_ms\": " << f(p.delayMs) << ",\n"
                << "  \"delay_feedback\": " << f(p.delayFeedback) << ",\n"
                << "  \"delay_mix\": " << f(p.delayMix) << ",\n"
                << "  \"haas_enabled\": " << b(p.haasEnabled) << ",\n"
                << "  \"haas_delay_ms\": " << f(p.haasDelayMs) << ",\n"
                << "  \"haas_delay_right\": " << b(p.haasDelayRight) << "\n"
                << "}\n";
            return ofs.good();
        }

        static bool loadPreset(std::string_view name, VoiceFXParams &p)
        {
            std::ifstream ifs(presetPath(name), std::ios::binary);
            if (!ifs)
                return false;
            std::ostringstream oss;
            oss << ifs.rdbuf();
            const auto kv = detail::parseFlatJsonObject(oss.str());
            if (kv.empty())
                return false;

            p.resetDefaults();
            p.inputPitchOffsetSt.store(detail::readFloat(kv, "input_pitch_offset_st", 0.0f));
            p.inputFormantOffsetSt.store(detail::readFloat(kv, "input_formant_offset_st", 0.0f));
            p.inputGainDb.store(detail::readFloat(kv, "input_gain_db", 0.0f));
            p.masterGainDb.store(detail::readFloat(kv, "master_gain_db", 0.0f));

            p.hpfEnabled.store(detail::readBool(kv, "hpf_enabled", true));
            p.hpfFreqHz.store(detail::readFloat(kv, "hpf_freq_hz", 80.0f));
            p.rnnoiseEnabled.store(detail::readBool(kv, "rnnoise_enabled", true));
            p.rnnoiseMix.store(detail::readFloat(kv, "rnnoise_mix", 1.0f));
            p.vadGateEnabled.store(detail::readBool(kv, "vad_gate_enabled", true));
            p.vadThreshold.store(detail::readFloat(kv, "vad_threshold", 0.55f));
            p.vadGraceMs.store(detail::readFloat(kv, "vad_grace_ms", 220.0f));
            p.vadLookaheadMs.store(detail::readFloat(kv, "vad_lookahead_ms", 25.0f));

            p.gateEnabled.store(detail::readBool(kv, "gate_enabled", true));
            p.gateThresholdDb.store(detail::readFloat(kv, "gate_threshold_db", -37.8f));
            p.gateAttackMs.store(detail::readFloat(kv, "gate_attack_ms", 3.0f));
            p.gateHoldMs.store(detail::readFloat(kv, "gate_hold_ms", 0.0f));
            p.gateReleaseMs.store(detail::readFloat(kv, "gate_release_ms", 100.0f));
            p.gateHysteresisDb.store(detail::readFloat(kv, "gate_hysteresis_db", 0.0f));

            p.pitch1Enabled.store(detail::readBool(kv, "pitch1_enabled", true));
            p.pitch1Semitones.store(detail::readFloat(kv, "pitch1_semitones", 1.0f));
            p.pitch1DryDb.store(detail::readFloat(kv, "pitch1_dry_db", 0.0f));
            p.pitch1WetDb.store(detail::readFloat(kv, "pitch1_wet_db", 0.0f));

            p.pitch2Enabled.store(detail::readBool(kv, "pitch2_enabled", true));
            p.pitch2Semitones.store(detail::readFloat(kv, "pitch2_semitones", 7.0f));
            p.pitch2FormantSemitones.store(detail::readFloat(kv, "pitch2_formant_semitones", 1.5f));
            p.pitch2WetDb.store(detail::readFloat(kv, "pitch2_wet_db", 0.0f));

            p.ottEnabled.store(detail::readBool(kv, "ott_enabled", true));
            p.ottDepth.store(detail::readFloat(kv, "ott_depth", 1.0f));
            p.ottTime.store(detail::readFloat(kv, "ott_time", 1.0f));
            p.ottUpward.store(detail::readFloat(kv, "ott_upward", 1.0f));
            p.ottDownward.store(detail::readFloat(kv, "ott_downward", 1.0f));
            p.ottInGainDb.store(detail::readFloat(kv, "ott_in_gain_db", 0.0f));
            p.ottOutGainDb.store(detail::readFloat(kv, "ott_out_gain_db", 7.5f));

            p.bitcrushEnabled.store(detail::readBool(kv, "bitcrush_enabled", true));
            p.bitcrushSampleRateHz.store(detail::readFloat(kv, "bitcrush_sample_rate_hz", 12800.0f));
            p.bitcrushQuantize.store(detail::readFloat(kv, "bitcrush_quantize", 0.0f));
            p.bitcrushBits.store(detail::readFloat(kv, "bitcrush_bits", 16.0f));
            p.bitcrushMix.store(detail::readFloat(kv, "bitcrush_mix", 1.0f));

            p.reverbEnabled.store(detail::readBool(kv, "reverb_enabled", true));
            p.reverbMix.store(detail::readFloat(kv, "reverb_mix", 0.205f));
            p.reverbDecayS.store(detail::readFloat(kv, "reverb_decay_s", 2.2f));
            p.reverbPredelayMs.store(detail::readFloat(kv, "reverb_predelay_ms", 15.0f));
            p.reverbDampingHz.store(detail::readFloat(kv, "reverb_damping_hz", 11000.0f));
            p.reverbLowcutHz.store(detail::readFloat(kv, "reverb_lowcut_hz", 220.0f));

            p.delayEnabled.store(detail::readBool(kv, "delay_enabled", true));
            p.delayMs.store(detail::readFloat(kv, "delay_ms", 200.0f));
            p.delayFeedback.store(detail::readFloat(kv, "delay_feedback", 0.25f));
            p.delayMix.store(detail::readFloat(kv, "delay_mix", 0.15f));

            p.haasEnabled.store(detail::readBool(kv, "haas_enabled", true));
            p.haasDelayMs.store(detail::readFloat(kv, "haas_delay_ms", 10.0f));
            p.haasDelayRight.store(detail::readBool(kv, "haas_delay_right", true));
            return true;
        }

        static bool deletePreset(std::string_view name)
        {
            if (name == kDefaultPresetName)
                return false;
            std::error_code ec;
            return std::filesystem::remove(presetPath(name), ec);
        }
    };

} // namespace dawn
