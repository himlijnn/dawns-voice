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
        const char *btnCancel;
        const char *btnYes;
        const char *btnNo;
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
        const char *tabAudioProc;
        const char *tabShortcuts;

        const char *groupShortcuts;
        const char *shortcutsHint;
        const char *hkPlaceholder;
        const char *hkToggleLive;
        const char *hkToggleBypass;
        const char *hkNextPreset;
        const char *hkPrevPreset;
        const char *hkRefreshDevices;
        const char *btnClear;
        const char *btnResetShortcuts;

        const char *groupPresets;
        const char *labelPreset;
        const char *presetTooltipHint;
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

        const char *labelStftWindow;
        const char *stftWindowHint;
        const char *groupBatchFiles;
        const char *btnImportAudio;
        const char *btnRemoveSelected;
        const char *btnClearList;
        const char *groupBatchExport;
        const char *labelBatchPreset;
        const char *labelBatchFormat;
        const char *batchFmtSource;
        const char *labelBatchOutDir;
        const char *batchOutDirPlaceholder;
        const char *btnBrowseDir;
        const char *btnStartExport;
        const char *btnCancelExport;
        const char *batchStatusIdle;
        const char *batchDlgOpenTitle;
        const char *batchFileFilter;
        const char *batchDlgDirTitle;
        const char *batchNoFiles;
        const char *batchCancelled;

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

        // Parameter tooltips
        const char *tipHpf;
        const char *tipHpfCutoff;
        const char *tipRnnoise;
        const char *tipRnnoiseMix;
        const char *tipVad;
        const char *tipVadThresh;
        const char *tipVadGrace;
        const char *tipVadLookahead;
        const char *tipGate;
        const char *tipGateThresh;

        const char *tipInputGain;
        const char *tipInputPitch;
        const char *tipInputFormant;
        const char *tipPitch1;
        const char *tipPitch1Shift;
        const char *tipPitch2;
        const char *tipPitch2Shift;
        const char *tipPitch2Formant;
        const char *tipMasterGain;

        const char *tipOtt;
        const char *tipOttDepth;
        const char *tipOttOutGain;
        const char *tipBitcrush;
        const char *tipBitcrushSr;
        const char *tipReverb;
        const char *tipReverbMix;
        const char *tipReverbDecay;
        const char *tipDelay;
        const char *tipDelayTime;
        const char *tipDelayMix;
        const char *tipHaas;
        const char *tipHaasDelay;

        const char *statusReady;
        const char *statusStopped;
        const char *statusReset;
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
            "软件图标由 lijnn 创作，基于游戏 vivid/stasis 的原创角色 Dawn Hisomeru。",
            "确定",
            "取消",
            "确定",
            "取消",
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
            "音频处理",
            "快捷键",

            "全局快捷键绑定",
            "按下单个按键或组合键以绑定，按 Esc 清除。",
            "请按下快捷键",
            "启动处理 / 停止：",
            "旁路切换：",
            "切换下一个预设：",
            "切换上一个预设：",
            "刷新音频设备：",
            "清除",
            "恢复默认",

            "预设管理",
            "当前预设：",
            "将光标置于各参数选项上可查看详细说明。",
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

            "分析窗口：",
            "推荐 50 ms；数值高时处理质量更好，但输出延迟更高。",
            "待处理音频文件",
            "导入音频...",
            "移除选中",
            "清空列表",
            "批量导出设置",
            "应用预设：",
            "导出格式：",
            "保留源格式",
            "输出目录：",
            "默认输出到源文件所在目录",
            "选择目录...",
            "开始批量导出",
            "取消导出",
            "支持 WAV / MP3 / OGG / FLAC，可保留源格式或指定导出格式。",
            "选择待处理的音频文件",
            "音频文件 (*.wav *.mp3 *.ogg *.flac);;所有文件 (*.*)",
            "选择输出目录",
            "请先导入至少一个音频文件。",
            "已取消批量导出。",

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

            "切除人声基频以下的低频底噪（如风声、桌面震动、电流嗡声）。",
            "低于该频率的低频成分将被衰减，一般人声建议 70–100 Hz。",
            "基于深度学习的实时语音降噪，可抑制风扇、键盘与环境噪声。",
            "控制降噪后信号与原声的混合比例（1.0 为完全降噪，调低可保留更多自然高频）。",
            "根据 RNNoise 语音概率自动开关门控，无人说话时静音以减少底噪泄露。",
            "判定为人声所需的最小概率阈值；过高易吞字，过低易误触发。",
            "停止说话后继续保持开启的时间，避免句尾或轻音被突然截断。",
            "提前缓冲少量音频，使门控在字头发出前平滑打开，避免吞掉开头辅音。",
            "按输入音量（dBFS）进行硬门控，低于门限的声音将被静音。",
            "触发噪声门开启的最低音量；环境安静时可调低，底噪大时适当调高。",

            "预处理后的输入增益；用于补偿麦克风音量偏小或避免过载削波。",
            "按自身声线微调输入音高（如男声可适当调高），以对齐目标声线区间。",
            "按自身声线微调输入共振峰（音色明暗与喉腔大小），配合输入音高使用。",
            "启用微失谐和声层，叠加细微音高偏移以增加电子合成感与厚度。",
            "微失谐和声层的半音偏移量（通常为小幅正负微调）。",
            "启用主音高与共振峰变换，是还原 Dawn 角色声线的核心处理模块。",
            "主声线的移调量（半音）；调高偏清亮尖细，调低偏低沉。",
            "独立调节声道共振峰（不改变音高）；调高偏清脆少女感，调低偏厚重。",
            "最终输出总音量调节；输出电平偏红削波时请适当调低。",

            "类似 OTT 的多段上下压缩器，同时提亮弱音与压制峰值，让声音更紧凑靠前。",
            "多段压缩的混合深度；声音发糊或齿音过重时可适当调低。",
            "多段压缩后的补偿增益，用于平衡压缩带来的音量变化。",
            "降低有效采样率以制造复古电子 / 像素游戏感的 Lo-Fi 颗粒失真。",
            "降采样目标频率；数值越低失真越明显，声音发糊听不清时可调高或关闭。",
            "为人声添加空间混响，营造空灵与空间包围感。",
            "混响干湿比；过高会导致咬字模糊，实时语音建议保持较低数值。",
            "混响尾音的衰减时长（秒）；数值越大空间感越空旷。",
            "立体声回声延迟效果，为尾音增加轻微层次感。",
            "每次回声的间隔时间（毫秒）。",
            "延迟回声的干湿比；过高容易干扰说话清晰度。",
            "通过微小的左右声道时间差制造立体声宽广感（单声道下可能产生轻微梳状滤波）。",
            "左右声道之间的延迟差（毫秒）；一般 5–15 ms 即可获得明显立体声宽度。",

            "就绪。实时监听请佩戴耳机，或输出至虚拟声卡接入 OBS / 语音软件。",
            "已停止。",
            "已恢复为 Dawn Hisomeru 默认参数。"};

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
            "Cancel",
            "Yes",
            "No",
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
            "Audio Processing",
            "Shortcuts",

            "Global Keyboard Shortcuts",
            "Press a key or combination to bind; press Esc to clear.",
            "Press shortcut",
            "Start / Stop Processing:",
            "Toggle Bypass:",
            "Next Preset:",
            "Previous Preset:",
            "Refresh Audio Devices:",
            "Clear",
            "Reset Default",

            "Preset Management",
            "Active Preset:",
            "Tip: Hover over any parameter to view detailed explanations.",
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

            "Analysis Window:",
            "Recommend 50 ms; higher values may improve audio quality, but increase output latency.",
            "Input Audio Files",
            "Import Audio...",
            "Remove Selected",
            "Clear List",
            "Batch Export Settings",
            "Preset:",
            "Format:",
            "Keep Source",
            "Output Folder:",
            "Default: same folder as source file",
            "Browse...",
            "Start Batch Export",
            "Cancel",
            "Supports WAV / MP3 / OGG / FLAC; exports in source or chosen format.",
            "Select Audio Files",
            "Audio Files (*.wav *.mp3 *.ogg *.flac);;All Files (*.*)",
            "Select Output Folder",
            "Please import at least one audio file first.",
            "Batch export cancelled.",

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

            "Cuts low-frequency rumble below speech (wind, desk vibration, hum).",
            "Frequencies below this cutoff are attenuated; 70–100 Hz is typical for voice.",
            "Neural real-time speech denoiser that suppresses fan, keyboard, and ambient noise.",
            "Wet/dry blend of denoised audio (1.0 = full denoise; lower keeps more natural highs).",
            "Automatically mutes non-speech segments using RNNoise voice probability.",
            "Minimum voice probability to open the gate; too high clips words, too low lets noise through.",
            "Time the gate stays open after speech stops, preventing abrupt word cutoffs.",
            "Short look-ahead buffer so the gate opens smoothly before initial consonants.",
            "Level-based noise gate that mutes audio below the dBFS threshold.",
            "Minimum input level to open the gate; raise in noisy rooms, lower in quiet rooms.",

            "Input gain before pitch shifting; boosts quiet mics or tames hot signals.",
            "Shifts input pitch to compensate for your own voice range before main FX.",
            "Shifts input formant (vocal tract timbre) to match your voice before main FX.",
            "Enables the subtle detuned harmony layer for synthetic thickness.",
            "Semitone shift for the detune layer (typically a small offset).",
            "Enables the main pitch & formant shifter — the core of Dawn's voice.",
            "Main pitch shift in semitones; higher sounds brighter, lower sounds deeper.",
            "Shifts vocal tract formant independently of pitch; higher sounds brighter, lower fuller.",
            "Final master output gain; lower if the output meter clips red.",

            "OTT-style multiband up/down compressor for a tight, bright, upfront presence.",
            "Blend depth of multiband compression; lower if speech sounds muddy or harsh.",
            "Post-compressor makeup gain to balance overall loudness.",
            "Reduces effective sample rate for a retro lo-fi / pixel-game texture.",
            "Target sample rate; lower adds stronger lo-fi grit, raise or disable for clearer speech.",
            "Adds spatial reverb for an airy, atmospheric feel.",
            "Reverb wet/dry mix; keep modest for clear speech intelligibility.",
            "Reverb tail decay time in seconds; higher creates a larger space.",
            "Stereo echo delay adding subtle depth to vocal tails.",
            "Delay time between echoes in milliseconds.",
            "Delay wet/dry mix; too high can clutter fast speech.",
            "Adds a tiny L/R channel delay for stereo width (subtle comb filtering in mono).",
            "Delay offset between left and right channels in ms (5–15 ms is typical).",

            "Ready. Use headphones for live monitoring, or route output to a virtual cable for OBS / voice apps.",
            "Stopped.",
            "Reset to Dawn Hisomeru default parameters."};

        return (lang == Lang::ZhCN) ? kZh : kEn;
    }

} // namespace dawn::i18n
