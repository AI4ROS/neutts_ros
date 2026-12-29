// Copyright (c) 2026 Miguel Ángel González Santamarta
//
// MIT License
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to
// deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
// sell copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
// FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
// IN THE SOFTWARE.

#ifndef NEUTTS_ROS__WAV_LOADER_HPP
#define NEUTTS_ROS__WAV_LOADER_HPP

#include <string>
#include <vector>

namespace neutts_ros {

/**
 * @brief Mono floating point audio loaded from a WAV file.
 */
struct WavData {
  /** @brief Mono samples normalized to [-1, 1]. */
  std::vector<float> samples;
  /** @brief Sample rate in Hz. */
  int sample_rate{0};
};

/**
 * @brief Load a PCM or IEEE float WAV file as mono float samples.
 *
 * Supports 8/16/24/32-bit PCM, 32/64-bit IEEE float and
 * WAVE_FORMAT_EXTENSIBLE. Multi-channel input is averaged to mono.
 *
 * @param path WAV file path.
 * @param out Loaded audio on success.
 * @param error Human-readable error on failure.
 * @return true on success, false otherwise.
 */
bool load_wav_mono(const std::string &path, WavData &out, std::string &error);

} // namespace neutts_ros

#endif
