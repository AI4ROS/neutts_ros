# neutts_ros

This repository provides a set of ROS 2 packages to integrate [NeuTTS Mini 1](https://huggingface.co/neuphonic/neutts-mini-1), a small on-device text-to-speech model from [Neuphonic](https://github.com/neuphonic/neutts), into ROS 2 using [audio_common](https://github.com/mgonzs13/audio_common) and [huggingface_hub_cpp](https://github.com/AI4ROS/huggingface-hub-cpp). The packages support streaming speech synthesis, built-in voices, and optional voice cloning.

<div align="center">

[![License: MIT](https://img.shields.io/badge/GitHub-MIT-informational)](https://opensource.org/license/mit) [![GitHub release](https://img.shields.io/github/release/AI4ROS/neutts_ros.svg)](https://github.com/AI4ROS/neutts_ros/releases) [![Code Size](https://img.shields.io/github/languages/code-size/AI4ROS/neutts_ros.svg?branch=main)](https://github.com/AI4ROS/neutts_ros?branch=main) [![Last Commit](https://img.shields.io/github/last-commit/AI4ROS/neutts_ros.svg)](https://github.com/AI4ROS/neutts_ros/commits/main) [![GitHub issues](https://img.shields.io/github/issues/AI4ROS/neutts_ros)](https://github.com/AI4ROS/neutts_ros/issues) [![GitHub pull requests](https://img.shields.io/github/issues-pr/AI4ROS/neutts_ros)](https://github.com/AI4ROS/neutts_ros/pulls) [![Contributors](https://img.shields.io/github/contributors/AI4ROS/neutts_ros.svg)](https://github.com/AI4ROS/neutts_ros/graphs/contributors) [![Python Formatter Check](https://github.com/AI4ROS/neutts_ros/actions/workflows/python-formatter.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/python-formatter.yml?branch=main) [![C++ Formatter Check](https://github.com/AI4ROS/neutts_ros/actions/workflows/cpp-formatter.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/cpp-formatter.yml?branch=main) [![Doxygen Deployment](https://github.com/AI4ROS/neutts_ros/actions/workflows/doxygen-deployment.yml/badge.svg)](https://ai4ros.github.io/neutts_ros/latest)

| ROS 2 Distro |                          Branch                          |                                                                                                    Build status                                                                                                    |                                                                Docker Image                                                                 |
| :----------: | :------------------------------------------------------: | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------: | :-----------------------------------------------------------------------------------------------------------------------------------------: |
|  **Humble**  | [`main`](https://github.com/AI4ROS/neutts_ros/tree/main) |  [![Humble Build](https://github.com/AI4ROS/neutts_ros/actions/workflows/humble-build-test.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/humble-build-test.yml?branch=main)   |  [![Docker Image](https://img.shields.io/badge/Docker%20Image%20-humble-blue)](https://hub.docker.com/r/mgons/neutts_ros/tags?name=humble)  |
|  **Jazzy**   | [`main`](https://github.com/AI4ROS/neutts_ros/tree/main) |    [![Jazzy Build](https://github.com/AI4ROS/neutts_ros/actions/workflows/jazzy-build-test.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/jazzy-build-test.yml?branch=main)    |   [![Docker Image](https://img.shields.io/badge/Docker%20Image%20-jazzy-blue)](https://hub.docker.com/r/mgons/neutts_ros/tags?name=jazzy)   |
|  **Kilted**  | [`main`](https://github.com/AI4ROS/neutts_ros/tree/main) |  [![Kilted Build](https://github.com/AI4ROS/neutts_ros/actions/workflows/kilted-build-test.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/kilted-build-test.yml?branch=main)   |  [![Docker Image](https://img.shields.io/badge/Docker%20Image%20-kilted-blue)](https://hub.docker.com/r/mgons/neutts_ros/tags?name=kilted)  |
| **Lyrical**  | [`main`](https://github.com/AI4ROS/neutts_ros/tree/main) | [![Lyrical Build](https://github.com/AI4ROS/neutts_ros/actions/workflows/lyrical-build-test.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/lyrical-build-test.yml?branch=main) | [![Docker Image](https://img.shields.io/badge/Docker%20Image%20-lyrical-blue)](https://hub.docker.com/r/mgons/neutts_ros/tags?name=lyrical) |
| **Rolling**  | [`main`](https://github.com/AI4ROS/neutts_ros/tree/main) | [![Rolling Build](https://github.com/AI4ROS/neutts_ros/actions/workflows/rolling-build-test.yml/badge.svg?branch=main)](https://github.com/AI4ROS/neutts_ros/actions/workflows/rolling-build-test.yml?branch=main) |                                                                      -                                                                      |

</div>

## Table of Contents

1. [Packages](#packages)
2. [Installation](#installation)
3. [Docker](#docker)
4. [Usage](#usage)
5. [Interfaces](#interfaces)
6. [Params](#params)
7. [Models](#models)
8. [Demos](#demos)
9. [License](#license)

## Packages

| Package          | Description                                                                                  |
| ---------------- | -------------------------------------------------------------------------------------------- |
| `neutts_msgs`    | ROS 2 service interfaces, including `CloneVoice`                                             |
| `neutts_vendor`  | Builds and exports the pinned `libneutts` C runtime, text data, built-in voices and licenses |
| `neutts_ros`     | `neutts_node`, a lifecycle TTS node exposing `/say`, `/audio` and `/clone_voice`             |
| `neutts_bringup` | Launch files and parameter files                                                             |
| `neutts_demos`   | Voice-cloning demo client and bundled Spanish reference audio                                |

## Installation

```shell
cd ~/ros2_ws/src
git clone https://github.com/AI4ROS/neutts_ros.git
cd ~/ros2_ws
vcs import src < src/neutts_ros/dependencies.repos
rosdep install --from-paths src --ignore-src -r -y
colcon build
```

The build machine needs network access because `neutts_vendor` downloads the pinned NeuTTS, ggml, ICU and OpenJTalk sources. It requires CMake 3.20+ and a C++20 compiler (GCC 11+ or Clang 16+). The CPU must support AVX2/FMA/F16C on x86-64, or be an ARM Linux CPU with `armv8.2-a+dotprod+fp16` (Raspberry Pi 5, AWS Graviton2 and newer) for the ARM build.

## Docker

Build the neutts_ros docker. You can choose the ROS 2 distribution with `ROS_DISTRO` (defaults to `humble`):

```shell
docker build -t neutts_ros --build-arg ROS_DISTRO=jazzy .
```

Run the docker container:

```shell
docker run -it --rm --device /dev/snd neutts_ros
```

## Usage

```shell
ros2 launch neutts_bringup neutts.launch.py
ros2 action send_goal /say audio_common_msgs/action/TTS "{'text': 'Hello from NeuTTS in ROS 2.'}"
```

### Spanish Example

```shell
ros2 launch neutts_bringup neutts_spanish.launch.py
ros2 action send_goal /say audio_common_msgs/action/TTS "{'text': 'Hola desde NeuTTS en ROS 2.'}"
```

### Voice Cloning Example

```shell
ros2 launch neutts_bringup neutts_cloning.launch.py
ros2 service call /clone_voice neutts_msgs/srv/CloneVoice \
  "{name: 'my_voice', audio_path: '/tmp/me.wav', transcript: 'Every word I say in the recording.', language: 'en'}"
```

Then launch with `voice.path` set to the returned `.mtv` path, `voice.transcript` to the transcript, and `voice.language` to the language. The WAV recording should be 5-8 seconds of clean speech; the loader accepts 8/16/24/32-bit PCM or 32/64-bit IEEE float, mono or multi-channel, at 8-192 kHz.

## Interfaces

| Interface      | Type                                 | Direction | Description                                                                        |
| -------------- | ------------------------------------ | --------- | ---------------------------------------------------------------------------------- |
| `/say`         | `audio_common_msgs/action/TTS`       | Action    | Synthesizes text and publishes streaming audio on `/audio`                         |
| `/audio`       | `audio_common_msgs/msg/AudioStamped` | Pub       | Mono float32 audio at 24 kHz (remapped to `/audio/out` in bringup launches)        |
| `/clone_voice` | `neutts_msgs/srv/CloneVoice`         | Service   | Clones a voice from a WAV file or inline samples; available with `cloning.enabled` |

## Params

### General Parameters

| Param      | Type     | Default | Description                                         |
| ---------- | -------- | ------- | --------------------------------------------------- |
| `chunk`    | `int32`  | `512`   | Chunk size in samples for audio publication         |
| `frame_id` | `string` | `""`    | Frame ID attached to published AudioStamped headers |

### Model Parameters (`model.*`)

| Param                     | Type     | Default                            | Description                                                                |
| ------------------------- | -------- | ---------------------------------- | -------------------------------------------------------------------------- |
| `model.repo`              | `string` | `"unileon-robotics/neutts-mini-1"` | Hugging Face repository for model downloads                                |
| `model.backbone_filename` | `string` | `"neutts-backbone-q8_0.gguf"`      | Backbone filename in `model.repo`                                          |
| `model.backbone_path`     | `string` | `""`                               | Local backbone path; if empty, downloaded from `model.repo`                |
| `model.decoder_filename`  | `string` | `"neutts-decoder-q8_0.gguf"`       | Decoder filename in `model.repo`                                           |
| `model.decoder_path`      | `string` | `""`                               | Local decoder path; if empty, downloaded from `model.repo`                 |
| `model.encoder_filename`  | `string` | `"neutts-voice-encoder-q8_0.gguf"` | Voice encoder filename in `model.repo`                                     |
| `model.encoder_path`      | `string` | `""`                               | Local encoder path; if empty, downloaded when `cloning.enabled` is `true`  |
| `model.data_dir`          | `string` | `""`                               | Text front-end data dir; if empty, uses the directory from `neutts_vendor` |
| `model.voices_dir`        | `string` | `""`                               | Built-in voices dir; if empty, uses the directory from `neutts_vendor`     |
| `model.n_threads`         | `int32`  | `0`                                | CPU threads; `0` picks a default                                           |
| `model.telemetry`         | `bool`   | `false`                            | Telemetry flag passed to libneutts                                         |

### Voice Parameters (`voice.*`)

| Param              | Type     | Default    | Description                                                    |
| ------------------ | -------- | ---------- | -------------------------------------------------------------- |
| `voice.name`       | `string` | `"arthur"` | Built-in voice name from `voices.json`                         |
| `voice.path`       | `string` | `""`       | Local `.mtv` path; overrides `voice.name`                      |
| `voice.transcript` | `string` | `""`       | Transcript of the recording; looked up for built-in voices     |
| `voice.language`   | `string` | `""`       | Language code; looked up for built-in voices, otherwise `"en"` |

### Synthesis Parameters (`synthesis.*`)

| Param                 | Type    | Default | Description                                                              |
| --------------------- | ------- | ------- | ------------------------------------------------------------------------ |
| `synthesis.seed`      | `int64` | `-1`    | Fixed seed for deterministic output; `-1` picks a fresh seed per request |
| `synthesis.sentences` | `bool`  | `true`  | Synthesize sentence by sentence for long text                            |

### Cloning Parameters (`cloning.*`)

| Param              | Type     | Default                  | Description                                        |
| ------------------ | -------- | ------------------------ | -------------------------------------------------- |
| `cloning.enabled`  | `bool`   | `false`                  | Advertise `/clone_voice` and allow creating voices |
| `cloning.save_dir` | `string` | `~/.cache/neutts/voices` | Default directory for new `.mtv` voices            |

## Models

No manual download step is needed. On first launch, `neutts_ros` downloads the model files from the public mirror [`unileon-robotics/neutts-mini-1`](https://huggingface.co/unileon-robotics/neutts-mini-1) using `huggingface_hub_cpp` and caches them under `~/.cache/huggingface/hub`.

- Backbone and decoder are downloaded on startup.
- The voice encoder is downloaded only when `cloning.enabled` is `true`.
- The Japanese dictionary is downloaded only when `voice.language` is `ja`.

You can point `model.backbone_path`, `model.decoder_path` or `model.encoder_path` at local files to skip a download, or change `model.repo` and the corresponding `model.*_filename` parameters.

## Demos

The voice-cloning demo waits for speech from the microphone, records up to 10 seconds, trims leading/trailing silence and long pauses, prompts you to say the Spanish transcript, clones the voice in memory, and leaves it active for `/say`. It does not play anything automatically:

```shell
ros2 launch neutts_bringup neutts_cloning_demo.launch.py
```

If you do not have a microphone, use the bundled Spanish (Spain) reference audio instead:

```shell
ros2 launch neutts_bringup neutts_cloning_demo.launch.py use_microphone:=false
```

The launch arguments `voice_name`, `record_seconds`, `transcript`, `language`, `play_text`, `launch_audio_player`, and `channels` can be overridden. `audio_common/audio_player_node` is launched by default so you can send a `/say` goal manually and hear the cloned voice; set `play_text` if you want the demo to say something automatically, or `launch_audio_player:=false` to disable playback. The recording and cloned voice are handled in memory by the demo; use `/clone_voice` with `temporary: false` (default) if you want to persist a `.mtv` file.

Then, send a goal to test it:

```shell
ros2 action send_goal /say audio_common_msgs/action/TTS "{'text': 'Hola.'}"
```

## License

The wrapper packages in this repository are MIT licensed (see `LICENSE`). The vendored NeuTTS runtime and model files remain under the upstream [NeuTTS Open License v1.1](https://github.com/neuphonic/neutts/blob/v2.1.0/LICENSE); a copy is installed under `share/neutts_vendor/licenses/`.
