<div align="center">

<img src="misc/icon_512.png" width="128" />

<p></p>

# Dawn's Voice ![](https://img.shields.io/badge/C%2B%2B-f34b7d?style=flat-square&logo=cplusplus&logoColor=white) ![](https://img.shields.io/badge/Qt-41cd52?style=flat-square&logo=qt&logoColor=white)

### [English](README.md) | [简体中文](README.zh-Hans.md)

> *Real-time recreation of Dawn Hisomeru's voice*

</div>

A real-time voice changer written in C++ that recreates the voice of Dawn Hisomeru from the game vivid/stasis, with cross-platform support for Windows, macOS, and Linux. Route processed audio directly into OBS Studio and other apps via a virtual audio cable.

## Features

- Real-time audio processing chain
  - Adjustable STFT analysis window for latency vs. quality
- Multiple output devices
  - Route to a virtual audio cable and monitor on headphones simultaneously
- AI denoising and voice activity gating
- Batch audio file processing
- Customizable global shortcuts
- Built-in default preset with parameter tuning and preset switching

Hover over any parameter option to view detailed explanations.

## Quick Start

Download the latest build from [Releases](https://github.com/himlijnn/dawns-voice/releases) and run it.

> [!TIP]
> For best results, adjust the options as needed and test before use.
> - **Analysis window**: Defaults to 50 ms. Higher values improve processing quality at the cost of higher output latency; locked while audio processing is running.
> - **Denoise & Gate**: If speech gets clipped in a quiet room, lower **VAD Trigger Threshold** and **Noise Gate Threshold**.
> - **Pitch matching**: If your natural voice is lower, raise **Input Pitch Offset** (e.g., around 6.0 st for adult male voices).
> - **Clarity**: **Target Sample Rate** defaults to 12800 Hz; raise it to around 16000 Hz if your voice sounds muddy while streaming.
> - **Background tray**: Closing the window minimizes to the system tray by default. The tray icon indicates live status.

### Example: Connect to OBS Studio

Install a virtual audio cable tool. Below uses [VB-Cable](https://vb-audio.com/Cable/) on Windows as an example:

Configure audio routing under the **General** tab:
- Input Device: `your microphone`
- Output Device: `CABLE Input (VB-Audio Virtual Cable)`
- Add Output (optional): `your headphones` for live monitoring

Click **Start Processing**, then select `CABLE Output (VB-Audio Virtual Cable)` under **Settings > Audio > Mic/Auxiliary Audio** in OBS Studio.

## Build from Source

### 1. Requirements

- C++ 23 compiler (GCC 13+ / Clang 17+ / MinGW)
- CMake 3.25+ and [Ninja](https://github.com/ninja-build/ninja)
- Qt 6

### 2. Build

```bash
cmake --workflow --preset release
```

## Open Source Licenses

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

App icon is an original artwork by lijnn, based on Dawn Hisomeru from the game vivid/stasis.
