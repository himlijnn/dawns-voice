// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace dawn::i18n
{

    enum class Lang
    {
        ZhCN,
        En
    };

    inline Lang parseLang(std::string_view code) noexcept
    {
        return (code == "zh_CN" || code == "zh") ? Lang::ZhCN : Lang::En;
    }

    inline const char *langCode(Lang l) noexcept
    {
        return (l == Lang::ZhCN) ? "zh_CN" : "en";
    }

    struct Strings
    {
        const char *appTitle;
        const char *menuFile;
        const char *menuPresets;
        const char *menuPreferences;
        const char *menuHelp;
        const char *actionCheckUpdates;
        const char *actionAbout;
        const char *aboutTitle;
        const char *aboutSubtitle;
        const char *aboutLicensesGroup;
        const char *aboutIconCredit;
        const char *btnOk;
        const char *menuLanguage;
        const char *menuTheme;
        const char *themeSystem;
        const char *themeLight;
        const char *themeDark;
        const char *actionOpenConfigDir;
        const char *actionRestart;
        const char *actionQuit;
        const char *actionMinimizeToTray;
        const char *trayShow;
        const char *trayHide;
        const char *trayPresetPrefix;
        const char *trayStatusLive;
        const char *trayStatusBypass;
        const char *trayStatusStopped;
        const char *trayMinimizedNotice;
        const char *msgHotkeyConflict;

        const char *tabGeneral;
        const char *tabPresetConfig;
        const char *tabShortcuts;

        const char *groupShortcuts;
        const char *shortcutsHint;
        const char *hkToggleLive;
        const char *hkToggleBypass;
        const char *hkNextPreset;
        const char *hkPrevPreset;
        const char *hkAutoCalib;
        const char *hkRefreshDevices;
        const char *btnClear;
        const char *btnResetShortcuts;

        const char *groupPresets;
        const char *labelPreset;
        const char *btnSave;
        const char *btnSaveAs;
        const char *btnDelete;
        const char *btnResetDefault;
        const char *dlgSaveAsTitle;
        const char *dlgSaveAsPrompt;
        const char *dlgDeleteTitle;
        const char *dlgDeleteConfirm;
        const char *msgCannotDeleteDefault;
        const char *msgPresetSaved;
        const char *msgPresetLoaded;
        const char *msgPresetDeleted;

        const char *checkLowLatency;

        const char *groupRouting;
        const char *labelInputMic;
        const char *labelOutputDev;
        const char *labelOutputDevN;
        const char *sysDefault;
        const char *btnRefresh;
        const char *btnAddOutput;
        const char *btnRemoveOutput;
        const char *btnStartLive;
        const char *btnStopLive;
        const char *btnBypass;

        const char *groupMonitor;
        const char *meterInputRaw;
        const char *meterPostDenoise;
        const char *meterVad;
        const char *meterOutputLR;
        const char *btnAutoCalib;
        const char *vadOpen;
        const char *vadMute;

        const char *tabDenoise;
        const char *tabPitch;
        const char *tabFx;

        // Standard audio / DSP terminology
        const char *chkHpf;
        const char *lblHpfCutoff;
        const char *chkRnnoise;
        const char *lblRnnoiseMix;
        const char *chkVad;
        const char *lblVadThresh;
        const char *lblVadGrace;
        const char *lblVadLookahead;
        const char *chkGate;
        const char *lblGateThresh;

        const char *lblInputGain;
        const char *lblInputPitch;
        const char *lblInputFormant;
        const char *chkPitch1;
        const char *lblPitch1Shift;
        const char *chkPitch2;
        const char *lblPitch2Shift;
        const char *lblPitch2Formant;
        const char *lblMasterGain;

        const char *chkOtt;
        const char *lblOttDepth;
        const char *lblOttOutGain;
        const char *chkBitcrush;
        const char *lblBitcrushSr;
        const char *chkReverb;
        const char *lblReverbMix;
        const char *lblReverbDecay;
        const char *chkDelay;
        const char *lblDelayTime;
        const char *lblDelayMix;
        const char *chkHaas;
        const char *lblHaasDelay;

        const char *statusReady;
        const char *statusStopped;
        const char *statusReset;
        const char *statusSpeakFirst;
    };

    inline const Strings &tr(Lang lang) noexcept
    {
        static constexpr Strings kZh{
            "Dawn's Voice",
            "文件(&F)",
            "预设(&R)",
            "首选项(&P)",
            "帮助(&H)",
            "检查更新",
            "关于",
            "关于 Dawn's Voice",
            "实时还原 Dawn Hisomeru 的语音效果",
            "开源许可",
            "软件图标由 lijnn 独立创作，基于游戏 vivid/stasis 的原创角色 Dawn Hisomeru。",
            "确定",
            "语言",
            "主题",
            "跟随系统",
            "浅色",
            "深色",
            "打开配置目录",
            "重新启动",
            "退出",
            "关闭时最小化到系统托盘",
            "显示窗口",
            "隐藏窗口",
            "预设：",
            "运行中",
            "旁路",
            "已停止",
            "程序已最小化到系统托盘，实时变声仍在后台运行。",
            "全局快捷键注册失败（可能已被其他程序占用）：",

            "通用",
            "预设配置",
            "快捷键",

            "全局快捷键绑定",
            "按下单个按键或组合键以绑定，按 Esc 清除。",
            "启动处理 / 停止：",
            "旁路切换：",
            "切换下一个预设：",
            "切换上一个预设：",
            "自动校准基频：",
            "刷新音频设备：",
            "清除",
            "恢复默认",

            "预设管理",
            "当前预设：",
            "保存",
            "另存为...",
            "删除",
            "恢复默认",
            "预设另存为",
            "请输入新预设名称：",
            "删除预设",
            "确定要删除当前预设吗？",
            "默认预设不可删除。",
            "预设已保存：",
            "已加载预设：",
            "已删除预设：",

            "低延迟模式 (适合实时推流)",

            "音频路由",
            "输入设备：",
            "输出设备：",
            "输出设备 %1：",
            "系统默认",
            "刷新设备",
            "新增输出",
            "移除",
            "启动处理",
            "停止",
            "旁路",

            "实时电平与状态监测",
            "输入电平：",
            "降噪后电平：",
            "语音激活 (VAD)：",
            "输出电平 (L/R)：",
            "自动校准基频",
            "开启",
            "静音",

            "降噪与门控",
            "音高与共振峰",
            "动态、失真与空间",

            "高通滤波 (HPF)",
            "截止频率：",
            "AI 语音降噪 (RNNoise)",
            "干湿比 (Mix)：",
            "语音激活门控 (VAD)",
            "触发阈值：",
            "保持时间 (Hold)：",
            "前瞻缓冲 (Look-Ahead)：",
            "噪声门 (Noise Gate)",
            "门限阈值：",

            "输入增益 (Input Gain)：",
            "输入音高偏置 (Input Pitch)：",
            "输入共振峰偏置 (Input Formant)：",
            "微失谐和声层 (Detune Layer)",
            "移调量 (Pitch Shift)：",
            "主音高与共振峰 (Pitch & Formant)",
            "移调量 (Pitch Shift)：",
            "共振峰偏移 (Formant Shift)：",
            "主输出增益 (Output Gain)：",

            "多段上下压缩 (Multiband Comp)",
            "压缩深度 (Depth)：",
            "补偿增益 (Makeup Gain)：",
            "降采样失真 (Bitcrusher)",
            "目标采样率 (Sample Rate)：",
            "混响 (Reverb)",
            "干湿比 (Mix)：",
            "衰减时间 (Decay)：",
            "延迟 (Delay)",
            "延迟时间 (Delay Time)：",
            "干湿比 (Mix)：",
            "哈斯立体声拓宽 (Haas Widener)",
            "声道延迟 (Channel Delay)：",

            "就绪。实时监听请佩戴耳机，或输出至虚拟声卡接入 OBS / 语音软件。",
            "已停止。",
            "已恢复为 Dawn Hisomeru 默认参数。",
            "请先对着麦克风说几句话以测量平均基频，再点击校准。"};

        static constexpr Strings kEn{
            "Dawn's Voice",
            "&File",
            "P&resets",
            "&Preferences",
            "&Help",
            "Check for Updates",
            "About",
            "About Dawn's Voice",
            "Real-time recreation of Dawn Hisomeru's voice",
            "Open Source Licenses",
            "App icon is an original artwork by lijnn, based on Dawn Hisomeru from the game vivid/stasis.",
            "OK",
            "Language",
            "Theme",
            "Follow System",
            "Light",
            "Dark",
            "Open Config Folder",
            "Restart",
            "Quit",
            "Minimize to System Tray on Close",
            "Show Window",
            "Hide Window",
            "Preset: ",
            "Live",
            "Bypass",
            "Stopped",
            "Minimized to system tray. Live audio processing continues in the background.",
            "Failed to register global hotkey (may already be in use): ",

            "General",
            "Preset Config",
            "Shortcuts",

            "Global Keyboard Shortcuts",
            "Press a key or combination to bind; press Esc to clear.",
            "Start / Stop Processing:",
            "Toggle Bypass:",
            "Next Preset:",
            "Previous Preset:",
            "Auto-Calibrate Pitch:",
            "Refresh Audio Devices:",
            "Clear",
            "Reset Default",

            "Preset Management",
            "Active Preset:",
            "Save",
            "Save As...",
            "Delete",
            "Reset Default",
            "Save Preset As",
            "Enter new preset name:",
            "Delete Preset",
            "Delete the currently selected preset?",
            "Built-in default preset cannot be deleted.",
            "Preset saved: ",
            "Preset loaded: ",
            "Preset deleted: ",

            "Low Latency Mode (Ideal for Live Streaming)",

            "Audio Routing",
            "Input Device:",
            "Output Device:",
            "Output %1:",
            "System Default",
            "Refresh Devices",
            "Add Output",
            "Remove",
            "Start Processing",
            "Stop",
            "Bypass",

            "Real-Time Level & Status Monitor",
            "Input Level:",
            "Post-Denoise:",
            "Voice Activity (VAD):",
            "Output Level (L/R):",
            "Auto-Calibrate Pitch",
            "ON",
            "MUTED",

            "Denoise & Gate",
            "Pitch & Formant",
            "Dynamics, Lo-Fi & Space",

            "High-Pass Filter (HPF)",
            "Cutoff Frequency:",
            "AI Noise Suppression (RNNoise)",
            "Mix:",
            "Voice Activity Gate (VAD)",
            "Trigger Threshold:",
            "Hold Time:",
            "Look-Ahead:",
            "Noise Gate",
            "Threshold:",

            "Input Gain:",
            "Input Pitch Offset:",
            "Input Formant Offset:",
            "Detune Harmony Layer",
            "Pitch Shift:",
            "Main Pitch & Formant",
            "Pitch Shift:",
            "Formant Shift:",
            "Output Gain:",

            "Multiband Up/Down Compressor",
            "Depth:",
            "Makeup Gain:",
            "Sample-Rate Reducer (Bitcrusher)",
            "Target Sample Rate:",
            "Reverb",
            "Mix:",
            "Decay Time:",
            "Delay",
            "Delay Time:",
            "Mix:",
            "Haas Stereo Widener",
            "Channel Delay:",

            "Ready. Use headphones for live monitoring, or route output to a virtual cable for OBS / voice apps.",
            "Stopped.",
            "Reset to Dawn Hisomeru default parameters.",
            "Speak a few words into the microphone first to measure your average pitch, then click calibrate."};

        return (lang == Lang::ZhCN) ? kZh : kEn;
    }

} // namespace dawn::i18n
