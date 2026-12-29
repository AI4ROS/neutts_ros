#!/usr/bin/env python3

# Copyright (c) 2026 Miguel Ángel González Santamarta
#
# MIT License
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

import math
import os
import struct
import sys
import time
import wave

import rclpy
from action_msgs.msg import GoalStatus
from ament_index_python.packages import get_package_share_directory
from audio_common_msgs.action import TTS
from audio_common_msgs.msg import AudioStamped
from rclpy.action import ActionClient
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data

from neutts_msgs.srv import CloneVoice


class CloneVoiceDemoNode(Node):

    DEFAULT_TRANSCRIPT = (
        "Hola, esta es una grabación de prueba para clonar mi voz en español. "
        "Me encanta este modelo de síntesis de voz."
    )
    DEFAULT_PLAY_TEXT = ""

    def __init__(self) -> None:
        super().__init__("clone_voice_demo_node")

        self.declare_parameter("use_microphone", True)
        self.declare_parameter("input_wav", "")
        self.declare_parameter("audio_topic", "/audio/in")
        self.declare_parameter("record_seconds", 10.0)
        self.declare_parameter("min_record_seconds", 2.0)
        self.declare_parameter("audio_timeout", 10.0)
        self.declare_parameter("speech_timeout", 30.0)
        self.declare_parameter("service_timeout", 120.0)
        self.declare_parameter("vad_threshold", 0.02)
        self.declare_parameter("silence_after_speech", 1.5)
        self.declare_parameter("max_pause_seconds", 1.2)
        self.declare_parameter("name", "mi_voz")
        self.declare_parameter("transcript", self.DEFAULT_TRANSCRIPT)
        self.declare_parameter("language", "es")
        self.declare_parameter("play_text", self.DEFAULT_PLAY_TEXT)

        self.use_microphone = bool(self.get_parameter("use_microphone").value)
        self.input_wav = self.get_parameter("input_wav").value
        self.audio_topic = self.get_parameter("audio_topic").value
        self.record_seconds = float(self.get_parameter("record_seconds").value)
        self.min_record_seconds = float(self.get_parameter("min_record_seconds").value)
        self.audio_timeout = float(self.get_parameter("audio_timeout").value)
        self.speech_timeout = float(self.get_parameter("speech_timeout").value)
        self.service_timeout = float(self.get_parameter("service_timeout").value)
        self.vad_threshold = float(self.get_parameter("vad_threshold").value)
        self.silence_after_speech = float(
            self.get_parameter("silence_after_speech").value
        )
        self.max_pause_seconds = float(self.get_parameter("max_pause_seconds").value)
        self.voice_name = self.get_parameter("name").value
        self.transcript = self.get_parameter("transcript").value
        self.language = self.get_parameter("language").value
        self.play_text = self.get_parameter("play_text").value

        self._recording_active = False
        self._capture_state = "idle"
        self._samples = []
        self._prebuffer = []
        self._sample_rate = 0
        self._last_audio_time = 0.0
        self._last_speech_frame = 0
        self._any_audio = False

        self.create_subscription(
            AudioStamped,
            self.audio_topic,
            self._audio_callback,
            qos_profile_sensor_data,
        )
        self.clone_client = self.create_client(CloneVoice, "/clone_voice")
        self.say_client = ActionClient(self, TTS, "/say")

    @staticmethod
    def _rms(samples) -> float:
        if not samples:
            return 0.0
        return math.sqrt(sum(float(sample) ** 2 for sample in samples) / len(samples))

    def _audio_callback(self, msg: AudioStamped) -> None:
        if not self._recording_active or self._capture_state == "done":
            return

        try:
            samples = self._to_mono_float(msg)
        except ValueError as error:
            self.get_logger().error(str(error))
            return

        if not samples:
            return

        if self._sample_rate == 0:
            self._sample_rate = msg.audio.info.rate

        self._any_audio = True
        self._last_audio_time = time.monotonic()
        level = self._rms(samples)

        if self._capture_state == "waiting":
            self._prebuffer.extend(samples)
            prebuffer_frames = int(0.3 * self._sample_rate)
            if len(self._prebuffer) > prebuffer_frames:
                self._prebuffer = self._prebuffer[-prebuffer_frames:]

            if level >= self.vad_threshold:
                self._samples = list(self._prebuffer)
                self._prebuffer = []
                self._capture_state = "recording"
                self._last_speech_frame = len(self._samples)
                self.get_logger().info("Voz detectada, grabando...")
            return

        if self._capture_state != "recording":
            return

        self._samples.extend(samples)
        if level >= self.vad_threshold:
            self._last_speech_frame = len(self._samples)

        elapsed = len(self._samples) / float(self._sample_rate)
        trailing_silence = (len(self._samples) - self._last_speech_frame) / float(
            self._sample_rate
        )

        if elapsed >= self.record_seconds:
            self._capture_state = "done"
        elif (
            elapsed >= self.min_record_seconds
            and trailing_silence >= self.silence_after_speech
        ):
            self._capture_state = "done"

    @staticmethod
    def _to_mono_float(msg: AudioStamped):
        info = msg.audio.info
        data = msg.audio.audio_data
        fmt = info.format

        if fmt == 1:
            samples = list(data.float32_data)
        elif fmt == 2:
            samples = [value / 2147483648.0 for value in data.int32_data]
        elif fmt == 8:
            samples = [value / 32768.0 for value in data.int16_data]
        elif fmt == 16:
            samples = [value / 128.0 for value in data.int8_data]
        elif fmt == 32:
            samples = [(value - 128) / 128.0 for value in data.uint8_data]
        else:
            raise ValueError(f"Unsupported audio format: {fmt}")

        channels = info.channels
        if channels <= 1:
            return samples

        mono = []
        for index in range(0, len(samples) - channels + 1, channels):
            frame = samples[index : index + channels]
            mono.append(sum(frame) / channels)
        return mono

    def _record(self):
        self._samples = []
        self._prebuffer = []
        self._sample_rate = 0
        self._capture_state = "waiting"
        self._last_speech_frame = 0
        self._any_audio = False
        self._last_audio_time = time.monotonic()
        self._recording_active = True

        self.get_logger().info(
            f"Habla ahora. Di: {self.transcript} " f"(máximo {self.record_seconds:.1f} s)"
        )

        start = time.monotonic()
        while rclpy.ok() and self._capture_state != "done":
            rclpy.spin_once(self, timeout_sec=0.1)
            now = time.monotonic()

            if not self._any_audio and now - start > self.audio_timeout:
                self.get_logger().error(
                    f"No se recibió audio en {self.audio_topic} "
                    f"durante {self.audio_timeout:.1f} s"
                )
                self._recording_active = False
                return None

            if self._any_audio and now - self._last_audio_time > 2.0:
                self.get_logger().error("Se detuvo la entrada de audio")
                self._recording_active = False
                return None

            if self._capture_state == "waiting" and now - start > self.speech_timeout:
                self.get_logger().error(
                    f"No se detectó voz en {self.speech_timeout:.1f} s. "
                    f"Prueba a hablar más alto o baja vad_threshold."
                )
                self._recording_active = False
                return None

        self._recording_active = False
        if self._capture_state != "done" or not self._samples or self._sample_rate <= 0:
            self.get_logger().error("No se grabó voz")
            return None

        cleaned = self._clean_samples(self._samples, self._sample_rate)
        if not cleaned:
            self.get_logger().error("No se detectó voz en la grabación")
            return None

        duration = len(cleaned) / float(self._sample_rate)
        self.get_logger().info(f"Locución limpia: {duration:.2f} s")
        return cleaned, self._sample_rate

    def _clean_samples(self, samples, sample_rate: int):
        window = max(1, int(0.02 * sample_rate))
        threshold = self.vad_threshold * 0.6

        active = []
        for start in range(0, len(samples) - window + 1, window):
            segment = samples[start : start + window]
            active.append(self._rms(segment) >= threshold)

        runs = []
        run_start = None
        for index, is_active in enumerate(active):
            if is_active and run_start is None:
                run_start = index
            elif not is_active and run_start is not None:
                runs.append((run_start * window, index * window))
                run_start = None
        if run_start is not None:
            runs.append((run_start * window, len(active) * window))

        if not runs:
            return []

        padding = int(0.15 * sample_rate)
        max_gap = int(self.max_pause_seconds * sample_rate)

        first_start, first_end = runs[0]
        cleaned = list(samples[max(0, first_start - padding) : first_end])
        previous_end = first_end

        for run_start_sample, run_end_sample in runs[1:]:
            gap = run_start_sample - previous_end
            if gap <= max_gap:
                cleaned.extend(samples[previous_end:run_end_sample])
            else:
                half = max_gap // 2
                cleaned.extend(samples[previous_end : previous_end + half])
                cleaned.extend(samples[run_start_sample - half : run_end_sample])
            previous_end = run_end_sample

        tail_end = min(len(samples), previous_end + padding)
        cleaned.extend(samples[previous_end:tail_end])
        return cleaned

    @staticmethod
    def _read_wav(path: str):
        with wave.open(path, "rb") as wav_file:
            channels = wav_file.getnchannels()
            sample_rate = wav_file.getframerate()
            width = wav_file.getsampwidth()
            frames = wav_file.getnframes()
            raw = wav_file.readframes(frames)

        if width == 1:
            pcm = [(value - 128) / 128.0 for value in raw]
        elif width == 2:
            values = struct.unpack(f"<{len(raw) // 2}h", raw)
            pcm = [value / 32768.0 for value in values]
        elif width == 3:
            pcm = []
            for index in range(0, len(raw), 3):
                value = raw[index] | (raw[index + 1] << 8) | (raw[index + 2] << 16)
                if value & 0x800000:
                    value |= ~0xFFFFFF
                pcm.append(value / 8388608.0)
        elif width == 4:
            values = struct.unpack(f"<{len(raw) // 4}i", raw)
            pcm = [value / 2147483648.0 for value in values]
        else:
            raise ValueError(f"Unsupported WAV sample width: {width}")

        if channels <= 1:
            return pcm, sample_rate

        mono = []
        for index in range(0, len(pcm) - channels + 1, channels):
            frame = pcm[index : index + channels]
            mono.append(sum(frame) / channels)
        return mono, sample_rate

    def _wait_for_service(self) -> bool:
        self.get_logger().info("Esperando al servicio /clone_voice...")
        if not self.clone_client.wait_for_service(timeout_sec=self.service_timeout):
            self.get_logger().error(
                "El servicio /clone_voice no está disponible. "
                "¿Está activado cloning.enabled y neutts_node en ejecución?"
            )
            return False
        return True

    def _clone(self, samples, sample_rate: int) -> bool:
        if not self._wait_for_service():
            return False

        request = CloneVoice.Request()
        request.name = self.voice_name
        request.samples = [float(sample) for sample in samples]
        request.sample_rate = int(sample_rate)
        request.transcript = self.transcript
        request.language = self.language
        request.activate = True
        request.temporary = True

        self.get_logger().info(
            f"Clonando voz '{self.voice_name}' ({self.language}) "
            f"con {len(samples) / float(sample_rate):.2f} s de audio..."
        )
        future = self.clone_client.call_async(request)
        rclpy.spin_until_future_complete(self, future, timeout_sec=self.service_timeout)

        if not future.done():
            self.get_logger().error("Tiempo de espera agotado al clonar la voz")
            return False

        response = future.result()
        if response is None or not response.success:
            message = response.message if response is not None else "sin respuesta"
            self.get_logger().error(f"Error al clonar la voz: {message}")
            return False

        if response.warnings:
            self.get_logger().warn(
                f"Avisos del clonado (máscara {response.warnings}): "
                f"{response.message}"
            )
        else:
            self.get_logger().info(response.message)
        return True

    def _say(self, text: str) -> bool:
        if not text:
            return True

        self.get_logger().info(f"Reproduciendo con la voz clonada: {text}")
        if not self.say_client.wait_for_server(timeout_sec=30.0):
            self.get_logger().error("El servidor /say no está disponible")
            return False

        goal = TTS.Goal()
        goal.text = text
        send_future = self.say_client.send_goal_async(goal)
        rclpy.spin_until_future_complete(
            self, send_future, timeout_sec=self.service_timeout
        )
        if not send_future.done():
            self.get_logger().error("Tiempo de espera agotado al enviar /say")
            return False

        goal_handle = send_future.result()
        if goal_handle is None or not goal_handle.accepted:
            self.get_logger().error("Petición /say rechazada")
            return False

        result_future = goal_handle.get_result_async()
        rclpy.spin_until_future_complete(
            self, result_future, timeout_sec=self.service_timeout
        )
        if not result_future.done():
            self.get_logger().error("Tiempo de espera agotado en /say")
            return False

        result = result_future.result()
        if result is None or result.status != GoalStatus.STATUS_SUCCEEDED:
            self.get_logger().error("La síntesis con la voz clonada falló")
            return False

        self.get_logger().info("Audio publicado en /audio/out")
        return True

    def run(self) -> bool:
        if self.input_wav:
            wav_path = os.path.expanduser(self.input_wav)
            samples, sample_rate = self._read_wav(wav_path)
        elif not self.use_microphone:
            wav_path = os.path.join(
                get_package_share_directory("neutts_demos"),
                "samples",
                "spanish_reference.wav",
            )
            samples, sample_rate = self._read_wav(wav_path)
        else:
            recorded = self._record()
            if recorded is None:
                return False
            samples, sample_rate = recorded

        if not self._clone(samples, sample_rate):
            return False

        return self._say(self.play_text)


def main():
    rclpy.init()
    node = CloneVoiceDemoNode()
    success = False
    try:
        success = node.run()
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()
    sys.exit(0 if success else 1)


if __name__ == "__main__":
    main()
