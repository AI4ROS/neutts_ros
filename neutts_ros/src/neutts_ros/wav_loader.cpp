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

#include "neutts_ros/wav_loader.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace neutts_ros {
namespace {

uint16_t read_u16(const uint8_t *data) {
  return static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8);
}

uint32_t read_u32(const uint8_t *data) {
  return static_cast<uint32_t>(data[0]) |
         (static_cast<uint32_t>(data[1]) << 8) |
         (static_cast<uint32_t>(data[2]) << 16) |
         (static_cast<uint32_t>(data[3]) << 24);
}

uint64_t read_u64(const uint8_t *data) {
  return static_cast<uint64_t>(read_u32(data)) |
         (static_cast<uint64_t>(read_u32(data + 4)) << 32);
}

double decode_pcm_sample(const uint8_t *data, uint16_t bits_per_sample) {
  switch (bits_per_sample) {
  case 8:
    return (static_cast<double>(data[0]) - 128.0) / 128.0;
  case 16: {
    const int16_t value = static_cast<int16_t>(read_u16(data));
    return static_cast<double>(value) / 32768.0;
  }
  case 24: {
    int32_t value = static_cast<int32_t>(data[0]) |
                    (static_cast<int32_t>(data[1]) << 8) |
                    (static_cast<int32_t>(data[2]) << 16);
    if ((value & 0x800000) != 0) {
      value |= ~0xFFFFFF;
    }
    return static_cast<double>(value) / 8388608.0;
  }
  case 32: {
    const int32_t value = static_cast<int32_t>(read_u32(data));
    return static_cast<double>(value) / 2147483648.0;
  }
  default:
    return 0.0;
  }
}

double decode_float_sample(const uint8_t *data, uint16_t bits_per_sample) {
  if (bits_per_sample == 32) {
    const uint32_t raw = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &raw, sizeof(value));
    return static_cast<double>(value);
  }
  if (bits_per_sample == 64) {
    const uint64_t raw = read_u64(data);
    double value = 0.0;
    std::memcpy(&value, &raw, sizeof(value));
    return value;
  }
  return 0.0;
}

} // namespace

bool load_wav_mono(const std::string &path, WavData &out, std::string &error) {
  out = WavData{};
  error.clear();

  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) {
    error = "Cannot open WAV file: " + path;
    return false;
  }

  const std::streamsize file_size = file.tellg();
  if (file_size < 12) {
    error = "WAV file is too small: " + path;
    return false;
  }
  file.seekg(0, std::ios::beg);

  std::vector<uint8_t> bytes(static_cast<size_t>(file_size));
  if (!file.read(reinterpret_cast<char *>(bytes.data()), file_size)) {
    error = "Cannot read WAV file: " + path;
    return false;
  }

  if (std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
      std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
    error = "File is not a RIFF/WAVE file: " + path;
    return false;
  }

  uint16_t audio_format = 0;
  uint16_t channels = 0;
  uint16_t block_align = 0;
  uint16_t bits_per_sample = 0;
  uint32_t sample_rate = 0;
  bool has_fmt = false;
  bool has_data = false;
  size_t data_offset = 0;
  size_t data_size = 0;

  size_t pos = 12;
  while (pos + 8 <= bytes.size()) {
    const uint8_t *chunk_id = bytes.data() + pos;
    const uint32_t chunk_size = read_u32(bytes.data() + pos + 4);
    pos += 8;
    if (chunk_size > bytes.size() - pos) {
      error = "Truncated WAV chunk in: " + path;
      return false;
    }

    if (std::memcmp(chunk_id, "fmt ", 4) == 0 && chunk_size >= 16) {
      const uint8_t *fmt = bytes.data() + pos;
      audio_format = read_u16(fmt);
      channels = read_u16(fmt + 2);
      sample_rate = read_u32(fmt + 4);
      block_align = read_u16(fmt + 12);
      bits_per_sample = read_u16(fmt + 14);
      if (audio_format == 0xFFFE && chunk_size >= 40) {
        audio_format = read_u16(fmt + 24);
      }
      has_fmt = true;
    } else if (std::memcmp(chunk_id, "data", 4) == 0 && !has_data) {
      data_offset = pos;
      data_size = chunk_size;
      has_data = true;
    }

    pos += chunk_size + (chunk_size & 1U);
  }

  if (!has_fmt || !has_data) {
    error = "WAV file is missing a fmt or data chunk: " + path;
    return false;
  }
  if (channels == 0 || sample_rate < 8000 || sample_rate > 192000) {
    error = "Unsupported WAV format (channels or sample rate) in: " + path;
    return false;
  }
  if (audio_format != 1 && audio_format != 3) {
    error = "WAV must be PCM or IEEE float: " + path;
    return false;
  }

  const bool is_float = audio_format == 3;
  const bool valid_bits =
      is_float ? (bits_per_sample == 32 || bits_per_sample == 64)
               : (bits_per_sample == 8 || bits_per_sample == 16 ||
                  bits_per_sample == 24 || bits_per_sample == 32);
  if (!valid_bits) {
    error = "Unsupported WAV bit depth in: " + path;
    return false;
  }

  const size_t bytes_per_sample = bits_per_sample / 8;
  const size_t frame_size = static_cast<size_t>(channels) * bytes_per_sample;
  const size_t stride =
      block_align >= frame_size ? static_cast<size_t>(block_align) : frame_size;
  const size_t frames = data_size / stride;
  if (frames == 0) {
    error = "WAV file contains no audio frames: " + path;
    return false;
  }

  out.sample_rate = static_cast<int>(sample_rate);
  out.samples.reserve(frames);

  for (size_t frame = 0; frame < frames; ++frame) {
    const uint8_t *frame_data = bytes.data() + data_offset + frame * stride;
    double sum = 0.0;
    for (uint16_t channel = 0; channel < channels; ++channel) {
      const uint8_t *sample =
          frame_data + static_cast<size_t>(channel) * bytes_per_sample;
      sum += is_float ? decode_float_sample(sample, bits_per_sample)
                      : decode_pcm_sample(sample, bits_per_sample);
    }
    const double value = sum / static_cast<double>(channels);
    const double clamped = std::max(-1.0, std::min(1.0, value));
    out.samples.push_back(static_cast<float>(clamped));
  }

  return true;
}

} // namespace neutts_ros
