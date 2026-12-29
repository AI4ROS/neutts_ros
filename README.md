# neutts_ros

ROS 2 packages for [NeuTTS Mini 1](https://huggingface.co/neuphonic/neutts-mini-1) with streaming speech synthesis and optional voice cloning.

## Packages

- `neutts_msgs`: ROS 2 service interfaces, including `CloneVoice`.
- `neutts_vendor`: builds and installs the pinned `libneutts` C runtime, text data, built-in voices and upstream license notices.
- `neutts_ros`: lifecycle node exposing `/say` (`audio_common_msgs/action/TTS`), `/audio`, and optional `/clone_voice` service.
- `neutts_demos`: voice-cloning demo client and bundled Spanish reference WAV.
- `neutts_bringup`: launch files and parameter files.

## Build

From the ROS 2 workspace root:

```shell
vcs import src < src/neutts_ros/dependencies.repos
rosdep install --from-paths src --ignore-src -r -y
colcon build
source install/setup.bash
```

The build machine needs network access because `neutts_vendor` downloads the pinned NeuTTS, ggml, ICU and OpenJTalk sources. It requires CMake 3.20+ and a C++20 compiler (GCC 11+ or Clang 16+). The CPU must support AVX2/FMA/F16C on x86-64, or be an ARM Linux CPU with `armv8.2-a+dotprod+fp16` (Raspberry Pi 5, AWS Graviton2 and newer) for the ARM build.

## Models

No manual download step is needed. On first launch, `neutts_ros` downloads the model files from the public mirror [`unileon-robotics/neutts-mini-1`](https://huggingface.co/unileon-robotics/neutts-mini-1) using `huggingface_hub_cpp` and caches them under `~/.cache/huggingface/hub`.

- Backbone and decoder are downloaded on startup.
- The voice encoder is downloaded only when `cloning.enabled` is `true`.
- The Japanese dictionary is downloaded only when `voice.language` is `ja`.

You can point `model.backbone_path`, `model.decoder_path` or `model.encoder_path` at local files to skip a download, or change `model.repo` and the corresponding `model.*_filename` parameters.

## Run

```shell
ros2 launch neutts_bringup neutts.launch.py
ros2 action send_goal /say audio_common_msgs/action/TTS \
  "{'text': 'Hello from NeuTTS in ROS 2.'}"
```

Spanish built-in voice:

```shell
ros2 launch neutts_bringup neutts_spanish.launch.py
```

Optional voice cloning:

```shell
ros2 launch neutts_bringup neutts_cloning.launch.py
ros2 service call /clone_voice neutts_msgs/srv/CloneVoice \
  "{name: 'my_voice', audio_path: '/tmp/me.wav', transcript: 'Every word I say in the recording.', language: 'en'}"
```

Then launch with `voice.path` set to the returned `.mtv` path, `voice.transcript` to the transcript, and `voice.language` to the language. The voice encoder is downloaded automatically when `cloning.enabled` is `true`. The WAV recording should be 5-8 seconds of clean speech; the loader accepts 8/16/24/32-bit PCM or 32/64-bit IEEE float, mono or multi-channel, at 8-192 kHz.

## Voice cloning demo

The demo waits for speech from the microphone, records up to 10 seconds, trims leading/trailing silence and long pauses, prompts you to say the Spanish transcript, clones the voice in memory, and leaves it active for `/say`. It does not play anything automatically:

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
ros2 action send_goal /say audio_common_msgs/action/TTS \
  "{'text': 'Hola.'}"
```

## Parameters

### General

| Parameter  | Type     | Default | Description                                  |
| ---------- | -------- | ------- | -------------------------------------------- |
| `chunk`    | `int`    | `512`   | Samples per published `AudioStamped` message |
| `frame_id` | `string` | `""`    | Frame ID for published headers               |

### Model (`model.*`)

| Parameter                 | Type     | Default                          | Description                                                 |
| ------------------------- | -------- | -------------------------------- | ----------------------------------------------------------- |
| `model.repo`              | `string` | `unileon-robotics/neutts-mini-1` | Hugging Face repository for model downloads                 |
| `model.backbone_filename` | `string` | `neutts-backbone-q8_0.gguf`      | Backbone filename in `model.repo`                           |
| `model.backbone_path`     | `string` | `""`                             | Local backbone path; empty downloads from `model.repo`      |
| `model.decoder_filename`  | `string` | `neutts-decoder-q8_0.gguf`       | Decoder filename in `model.repo`                            |
| `model.decoder_path`      | `string` | `""`                             | Local decoder path; empty downloads from `model.repo`       |
| `model.encoder_filename`  | `string` | `neutts-voice-encoder-q8_0.gguf` | Voice encoder filename in `model.repo`                      |
| `model.encoder_path`      | `string` | `""`                             | Local encoder path; empty downloads when cloning is enabled |
| `model.data_dir`          | `string` | `""`                             | Text front-end data dir; empty uses `neutts_vendor`         |
| `model.voices_dir`        | `string` | `""`                             | Built-in voices dir; empty uses `neutts_vendor`             |
| `model.n_threads`         | `int`    | `0`                              | CPU threads; `0` picks a default                            |
| `model.telemetry`         | `bool`   | `false`                          | Telemetry flag passed to libneutts                          |

### Voice and synthesis

| Parameter             | Type     | Default                  | Description                                                    |
| --------------------- | -------- | ------------------------ | -------------------------------------------------------------- |
| `voice.name`          | `string` | `"arthur"`               | Built-in voice name (from `voices.json`)                       |
| `voice.path`          | `string` | `""`                     | Local `.mtv` path; overrides `voice.name`                      |
| `voice.transcript`    | `string` | `""`                     | Transcript; looked up for built-in voices                      |
| `voice.language`      | `string` | `""`                     | Language code; looked up for built-in voices, otherwise `"en"` |
| `synthesis.seed`      | `int64`  | `-1`                     | Fixed seed; `-1` picks a fresh seed per request                |
| `synthesis.sentences` | `bool`   | `true`                   | Synthesize sentence by sentence for long text                  |
| `cloning.enabled`     | `bool`   | `false`                  | Advertise `/clone_voice` and allow creating voices             |
| `cloning.save_dir`    | `string` | `~/.cache/neutts/voices` | Default directory for new `.mtv` voices                        |
