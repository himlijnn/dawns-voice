<div align="center">

<img src="misc/icon.png" width="96" />

<p></p>

# Dawn's Voice ![](https://img.shields.io/badge/C%2B%2B-f34b7d?style=flat-square&logo=cplusplus&logoColor=white) ![](https://img.shields.io/badge/Qt-41cd52?style=flat-square&logo=qt&logoColor=white)

### [English](README.md) | [简体中文](README.zh-Hans.md)

> *Real-time recreation of Dawn Hisomeru's voice*

</div>

A real-time voice changer written in C++ that recreates the voice of Dawn Hisomeru from the game vivid/stasis, with cross-platform support for Windows, macOS, and Linux. Route processed audio directly into OBS Studio and other apps via a virtual audio cable.

## Features

- Real-time audio processing chain
- Low-latency mode
- AI denoising and voice activity gating
- Customizable global shortcuts
- Built-in default preset with parameter tuning and preset switching

## Quick Start

Download the latest build from [Releases](https://github.com/himlijnn/dawns-voice/releases) and run it.

> [!TIP]
> - **First-time calibration**: Voices vary widely across users. After starting processing, speak into your microphone for a few seconds and click **Auto-Calibrate Pitch** to automatically compensate your input pitch.
> - **Virtual audio cable**: Set **Output Device** to a virtual cable input, then select the virtual cable output as your microphone in OBS or voice apps. Headphones are recommended when monitoring live.
> - **Background tray**: Closing the window minimizes to the system tray by default. The tray icon indicates the current state, and right-clicking lets you switch presets directly.
> - If speech cuts out or drops softly spoken words, try lowering **Trigger Threshold (VAD)** or **Noise Gate Threshold** under **Denoise & Gate**.

## Build from Source

### 1. Requirements

- C++23 compiler (GCC 13+ / Clang 17+ / MinGW)
- CMake 3.25+ and [Ninja](https://github.com/ninja-build/ninja)
- Qt 6

### 2. Build

```bash
cmake --workflow --preset release
```

## Open Source Licenses

- [Qt](https://github.com/qt/qtbase) - LGPL-3.0
- [miniaudio](https://github.com/mackron/miniaudio) - MIT-0
- [RNNoise](https://github.com/xiph/rnnoise) - BSD-3-Clause
- [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) - MIT
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) - MIT

App icon is an original artwork by lijnn, based on Dawn Hisomeru from the game vivid/stasis.
