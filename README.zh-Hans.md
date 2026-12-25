<div align="center">

<img src="misc/icon.png" width="96" />

<p></p>

# Dawn's Voice ![](https://img.shields.io/badge/C%2B%2B-f34b7d?style=flat-square&logo=cplusplus&logoColor=white) ![](https://img.shields.io/badge/Qt-41cd52?style=flat-square&logo=qt&logoColor=white)

### [English](README.md) | [简体中文](README.zh-Hans.md)

> *实时还原 Dawn Hisomeru 的语音效果*

</div>

使用 C++ 开发的实时变声软件，还原游戏 vivid/stasis 角色 Dawn Hisomeru 的语音效果，提供 Windows / macOS / Linux 跨平台支持；配合虚拟声卡可将音频接入 OBS Studio 等工具。


## 功能

- 实时音频处理链
- 低延迟模式
- AI 降噪与语音激活
- 全局自定义快捷键
- 内置默认预设，支持修改参数和切换预设


## 快速开始

在 [Releases](https://github.com/himlijnn/dawns-voice/releases) 下载最新构建版并运行。

> [!TIP]
> - **首次校准**：不同用户声音差异较大，启动处理后对着麦克风说几句话，使用**自动校准基频**即可自动补偿输入音高。
> - **虚拟声卡**：将本软件的**输出设备**选为虚拟声卡输入端，再在 OBS 等语音软件中将麦克风选为虚拟声卡输出端；实时监听时建议佩戴耳机。
> - **后台运行**：关闭窗口默认最小化到系统托盘，托盘图标会指示当前状态，右键可直接切换预设。
> - 若出现断续或吞字，可在**降噪与门控**中适当调低 **VAD 触发阈值**或**噪声门门限阈值**。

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
- [miniaudio](https://github.com/mackron/miniaudio) - MIT-0
- [RNNoise](https://github.com/xiph/rnnoise) - BSD-3-Clause
- [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) - MIT
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) - MIT 



软件图标由 lijnn 独立创作，基于游戏 vivid/stasis 的原创角色 Dawn Hisomeru。
