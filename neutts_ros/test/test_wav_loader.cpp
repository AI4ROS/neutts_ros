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

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "neutts_ros/wav_loader.hpp"

namespace {

void append_u16(std::vector<uint8_t> &out, uint16_t value) {
  out.push_back(static_cast<uint8_t>(value & 0xFF));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
}

void append_u32(std::vector<uint8_t> &out, uint32_t value) {
  append_u16(out, static_cast<uint16_t>(value & 0xFFFF));
  append_u16(out, static_cast<uint16_t>((value >> 16) & 0xFFFF));
}

void append_tag(std::vector<uint8_t> &out, const char *tag) {
  out.insert(out.end(), tag, tag + 4);
}

std::string write_wav(const std::string &name, uint16_t format,
                      uint16_t channels, uint32_t sample_rate,
                      uint16_t bits_per_sample,
                      const std::vector<uint8_t> &data) {
  const std::string path = ::testing::TempDir() + "neutts_" + name + ".wav";
  const uint16_t block_align =
      static_cast<uint16_t>(channels * (bits_per_sample / 8));
  const uint32_t byte_rate = sample_rate * block_align;

  std::vector<uint8_t> bytes;
  append_tag(bytes, "RIFF");
  append_u32(bytes, 36 + static_cast<uint32_t>(data.size()));
  append_tag(bytes, "WAVE");
  append_tag(bytes, "fmt ");
  append_u32(bytes, 16);
  append_u16(bytes, format);
  append_u16(bytes, channels);
  append_u32(bytes, sample_rate);
  append_u32(bytes, byte_rate);
  append_u16(bytes, block_align);
  append_u16(bytes, bits_per_sample);
  append_tag(bytes, "data");
  append_u32(bytes, static_cast<uint32_t>(data.size()));
  bytes.insert(bytes.end(), data.begin(), data.end());

  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  return path;
}

} // namespace

TEST(WavLoader, LoadsMono16Bit) {
  const std::string path =
      write_wav("mono16", 1, 1, 8000, 16, {0x00, 0x00, 0x00, 0x40});
  neutts_ros::WavData data;
  std::string error;
  ASSERT_TRUE(neutts_ros::load_wav_mono(path, data, error)) << error;
  EXPECT_EQ(data.sample_rate, 8000);
  ASSERT_EQ(data.samples.size(), 2U);
  EXPECT_FLOAT_EQ(data.samples[0], 0.0f);
  EXPECT_FLOAT_EQ(data.samples[1], 0.5f);
}

TEST(WavLoader, DownmixesStereo16Bit) {
  std::vector<uint8_t> samples;
  append_u16(samples, 0x4000);
  append_u16(samples, 0xC000);
  append_u16(samples, 0x7FFF);
  append_u16(samples, 0x7FFF);
  const std::string path = write_wav("stereo16", 1, 2, 16000, 16, samples);

  neutts_ros::WavData data;
  std::string error;
  ASSERT_TRUE(neutts_ros::load_wav_mono(path, data, error)) << error;
  ASSERT_EQ(data.samples.size(), 2U);
  EXPECT_NEAR(data.samples[0], 0.0f, 1e-5f);
  EXPECT_NEAR(data.samples[1], 1.0f, 1e-4f);
}

TEST(WavLoader, LoadsFloat32) {
  const float values[2] = {-0.25f, 0.75f};
  std::vector<uint8_t> bytes(sizeof(values));
  std::memcpy(bytes.data(), values, sizeof(values));
  const std::string path = write_wav("float32", 3, 1, 24000, 32, bytes);

  neutts_ros::WavData data;
  std::string error;
  ASSERT_TRUE(neutts_ros::load_wav_mono(path, data, error)) << error;
  ASSERT_EQ(data.samples.size(), 2U);
  EXPECT_FLOAT_EQ(data.samples[0], -0.25f);
  EXPECT_FLOAT_EQ(data.samples[1], 0.75f);
}

TEST(WavLoader, RejectsNonWavFile) {
  const std::string path = ::testing::TempDir() + "neutts_not_a_wav.bin";
  std::ofstream file(path, std::ios::binary);
  file << "not a wave file";

  neutts_ros::WavData data;
  std::string error;
  EXPECT_FALSE(neutts_ros::load_wav_mono(path, data, error));
  EXPECT_FALSE(error.empty());
}
