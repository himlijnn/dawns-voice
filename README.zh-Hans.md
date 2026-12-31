<div align="center">

<img src="misc/icon_512.png" width="128" />

<p></p>

# Dawn's Voice ![](https://img.shields.io/badge/C%2B%2B-f34b7d?style=flat-square&logo=cplusplus&logoColor=white) ![](https://img.shields.io/badge/Qt-41cd52?style=flat-square&logo=qt&logoColor=white)

### [English](README.md) | [简体中文](README.zh-Hans.md)

> *实时还原 Dawn Hisomeru 的语音效果*

</div>

使用 C++ 开发的实时变声软件，还原游戏 vivid/stasis 角色 Dawn Hisomeru 的语音效果，提供 Windows / macOS / Linux 跨平台支持；配合虚拟声卡可将音频接入 OBS Studio 等工具。


## 功能

- 实时音频处理链
  - 可调节 STFT 分析窗口以权衡延迟与质量
- 多输出设备支持
  - 可同时输出至虚拟声卡与耳机监听
- AI 降噪与语音激活
- 批量音频文件处理
- 全局自定义快捷键
- 内置默认预设，支持修改参数和切换预设

将光标置于各参数选项上可查看详细说明。

## 快速开始

在 [Releases](https://github.com/himlijnn/dawns-voice/releases) 下载最新构建版并运行。

> [!TIP]
> 为达到最佳效果，使用前请按需修改选项并测试。
> - **分析窗口**：默认 50 ms。数值高时处理质量更好，但输出延迟更高；音频处理期间数值锁定。
> - **降噪与门控**：安静环境或出现吞字时，适当调低 **VAD 触发阈值** 与 **噪声门门限阈值**。
> - **音高匹配**：原声偏低可调高**输入音高偏置**（如成年男性约 6.0 st）。
> - **清晰度**：**目标采样率**默认 12800 Hz，若直播时声音模糊可调至 16000 Hz 左右。
> - **后台运行**：关闭窗口默认最小化到系统托盘，托盘图标会指示当前状态。

### 示例：接入 OBS Studio

安装任意虚拟声卡软件，以 Windows 下的 [VB-Cable](https://vb-audio.com/Cable/) 为例。

在**通用**选项卡中配置音频路由：
- 输入设备：`你的麦克风`
- 输出设备：`CABLE Input (VB-Audio Virtual Cable)`
- 新增输出（可选）：`你的耳机` 用于实时监听

点击**启动处理**后，在 OBS Studio 的**设置 > 音频 > 麦克风/辅助音频**中选择 `CABLE Output (VB-Audio Virtual Cable)` 即可。

## 从源码构建

### 1. 环境依赖

- 支持 C++ 23 的编译器（GCC 13+ / Clang 17+ / MinGW）
- CMake 3.25+ 与 [Ninja](https://github.com/ninja-build/ninja)
- Qt 6

### 2. 构建命令

```bash
cmake --workflow --preset release
```

## 开源许可


- [Qt](https://github.com/qt/qtbase) - LGPL-3.0
- [Free Lossless Audio Codec](https://github.com/xiph/flac) - BSD-3-Clause
- [miniaudio](https://github.com/mackron/miniaudio) - MIT-0
- [Ogg](https://github.com/xiph/ogg) - BSD-3-Clause
- [RNNoise](https://github.com/xiph/rnnoise) - BSD-3-Clause
- [Shine](https://github.com/toots/shine) - LGPL-2.0
- [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) - MIT
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) - MIT
- [stb](https://github.com/nothings/stb) - MIT
- [Vorbis](https://github.com/xiph/vorbis) - BSD-3-Clause

软件图标由 lijnn 独立创作，基于游戏 vivid/stasis 的原创角色 Dawn Hisomeru。
