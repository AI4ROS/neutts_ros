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

#include "neutts_ros/neutts_node.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if __has_include("rclcpp/version.h")
#include "rclcpp/version.h"
#if RCLCPP_VERSION_GTE(32, 0, 0)
#include <ament_index_cpp/get_package_share_path.hpp>
#else
#include <ament_index_cpp/get_package_share_directory.hpp>
#endif
#else
#include <ament_index_cpp/get_package_share_directory.hpp>
#endif

#include "huggingface_hub.h"
#include "neutts_ros/wav_loader.hpp"

using std::placeholders::_1;
using std::placeholders::_2;

namespace neutts_ros {
namespace {

std::string get_package_share(const std::string &package_name) {
#if __has_include("rclcpp/version.h")
#if RCLCPP_VERSION_GTE(32, 0, 0)
  return ament_index_cpp::get_package_share_path(package_name).string();
#else
  return ament_index_cpp::get_package_share_directory(package_name);
#endif
#else
  return ament_index_cpp::get_package_share_directory(package_name);
#endif
}

std::string expand_user(const std::string &path) {
  if (path.empty() || path[0] != '~') {
    return path;
  }
  if (path.size() > 1 && path[1] != '/') {
    return path;
  }
  const char *home = std::getenv("HOME");
  if (home == nullptr) {
    return path;
  }
  if (path.size() == 1) {
    return home;
  }
  return std::string(home) + path.substr(1);
}

bool file_exists(const std::string &path) {
  std::error_code ec;
  return !path.empty() && std::filesystem::exists(path, ec);
}

std::string download_model(const std::string &repo_id,
                           const std::string &filename) {
  if (repo_id.empty() || filename.empty()) {
    return "";
  }

  try {
    RCLCPP_INFO(rclcpp::get_logger("neutts_node"), "Downloading %s from %s",
                filename.c_str(), repo_id.c_str());
    auto result = huggingface_hub::hf_hub_download(repo_id, filename);
    if (result.success && !result.path.empty()) {
      return result.path;
    }
  } catch (const std::exception &e) {
    RCLCPP_ERROR(rclcpp::get_logger("neutts_node"),
                 "Error downloading %s from %s: %s", filename.c_str(),
                 repo_id.c_str(), e.what());
    return "";
  }

  RCLCPP_ERROR(rclcpp::get_logger("neutts_node"),
               "Failed to download %s from %s", filename.c_str(),
               repo_id.c_str());
  return "";
}

bool is_japanese_language(const std::string &language) {
  std::string base = language;
  std::transform(base.begin(), base.end(), base.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  const size_t separator = base.find_first_of("-_");
  if (separator != std::string::npos) {
    base = base.substr(0, separator);
  }
  return base == "ja";
}

const std::vector<std::string> kJapaneseDictionaryFiles = {
    "japanese/COPYING",      "japanese/char.bin",   "japanese/left-id.def",
    "japanese/matrix.bin",   "japanese/pos-id.def", "japanese/rewrite.def",
    "japanese/right-id.def", "japanese/sys.dic",    "japanese/unk.dic"};

void skip_json_ws(const std::string &text, size_t &pos) {
  while (pos < text.size() &&
         std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
    ++pos;
  }
}

bool parse_json_string(const std::string &text, size_t &pos,
                       std::string &value) {
  if (pos >= text.size() || text[pos] != '"') {
    return false;
  }
  ++pos;
  value.clear();
  while (pos < text.size()) {
    char c = text[pos++];
    if (c == '"') {
      return true;
    }
    if (c != '\\') {
      value.push_back(c);
      continue;
    }
    if (pos >= text.size()) {
      return false;
    }
    char escaped = text[pos++];
    switch (escaped) {
    case '"':
      value.push_back('"');
      break;
    case '\\':
      value.push_back('\\');
      break;
    case '/':
      value.push_back('/');
      break;
    case 'b':
      value.push_back('\b');
      break;
    case 'f':
      value.push_back('\f');
      break;
    case 'n':
      value.push_back('\n');
      break;
    case 'r':
      value.push_back('\r');
      break;
    case 't':
      value.push_back('\t');
      break;
    case 'u': {
      if (pos + 4 > text.size()) {
        return false;
      }
      unsigned int code_point = 0;
      for (int i = 0; i < 4; ++i) {
        char hex = text[pos++];
        code_point <<= 4;
        if (hex >= '0' && hex <= '9') {
          code_point |= static_cast<unsigned int>(hex - '0');
        } else if (hex >= 'a' && hex <= 'f') {
          code_point |= static_cast<unsigned int>(hex - 'a' + 10);
        } else if (hex >= 'A' && hex <= 'F') {
          code_point |= static_cast<unsigned int>(hex - 'A' + 10);
        } else {
          return false;
        }
      }
      if (code_point >= 0xD800 && code_point <= 0xDBFF) {
        if (pos + 6 > text.size() || text[pos] != '\\' ||
            text[pos + 1] != 'u') {
          return false;
        }
        pos += 2;
        unsigned int low = 0;
        for (int i = 0; i < 4; ++i) {
          char hex = text[pos++];
          low <<= 4;
          if (hex >= '0' && hex <= '9') {
            low |= static_cast<unsigned int>(hex - '0');
          } else if (hex >= 'a' && hex <= 'f') {
            low |= static_cast<unsigned int>(hex - 'a' + 10);
          } else if (hex >= 'A' && hex <= 'F') {
            low |= static_cast<unsigned int>(hex - 'A' + 10);
          } else {
            return false;
          }
        }
        code_point = 0x10000 + ((code_point - 0xD800) << 10) + (low - 0xDC00);
      }
      if (code_point <= 0x7F) {
        value.push_back(static_cast<char>(code_point));
      } else if (code_point <= 0x7FF) {
        value.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
        value.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
      } else if (code_point <= 0xFFFF) {
        value.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
        value.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
        value.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
      } else {
        value.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
        value.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3F)));
        value.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
        value.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
      }
      break;
    }
    default:
      value.push_back(escaped);
      break;
    }
  }
  return false;
}

struct BuiltinVoice {
  std::string language;
  std::string transcript;
  std::string replaced_by;
};

bool load_builtin_voices(const std::string &path,
                         std::map<std::string, BuiltinVoice> &voices,
                         std::string &error) {
  std::ifstream file(path);
  if (!file) {
    error = "Cannot open built-in voices metadata: " + path;
    return false;
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  const std::string text = buffer.str();

  size_t pos = 0;
  skip_json_ws(text, pos);
  if (pos >= text.size() || text[pos] != '{') {
    error = "Invalid JSON in voice metadata: " + path;
    return false;
  }
  ++pos;
  while (true) {
    skip_json_ws(text, pos);
    if (pos >= text.size()) {
      error = "Truncated voice metadata: " + path;
      return false;
    }
    if (text[pos] == '}') {
      ++pos;
      break;
    }
    std::string name;
    if (!parse_json_string(text, pos, name)) {
      error = "Invalid voice name in metadata: " + path;
      return false;
    }
    skip_json_ws(text, pos);
    if (pos >= text.size() || text[pos] != ':') {
      error = "Invalid voice object in metadata: " + path;
      return false;
    }
    ++pos;
    skip_json_ws(text, pos);
    if (pos >= text.size() || text[pos] != '{') {
      error = "Invalid voice object in metadata: " + path;
      return false;
    }
    ++pos;

    BuiltinVoice info;
    while (true) {
      skip_json_ws(text, pos);
      if (pos >= text.size()) {
        error = "Truncated voice object in metadata: " + path;
        return false;
      }
      if (text[pos] == '}') {
        ++pos;
        break;
      }
      std::string key;
      if (!parse_json_string(text, pos, key)) {
        error = "Invalid field in voice metadata: " + path;
        return false;
      }
      skip_json_ws(text, pos);
      if (pos >= text.size() || text[pos] != ':') {
        error = "Invalid field value in voice metadata: " + path;
        return false;
      }
      ++pos;
      skip_json_ws(text, pos);
      std::string value;
      if (!parse_json_string(text, pos, value)) {
        error = "Invalid string value in voice metadata: " + path;
        return false;
      }
      if (key == "language") {
        info.language = value;
      } else if (key == "transcript") {
        info.transcript = value;
      } else if (key == "replaced_by") {
        info.replaced_by = value;
      }
      skip_json_ws(text, pos);
      if (pos < text.size() && text[pos] == ',') {
        ++pos;
        continue;
      }
      if (pos < text.size() && text[pos] == '}') {
        ++pos;
        break;
      }
      error = "Invalid separator in voice metadata: " + path;
      return false;
    }
    voices[name] = info;
    skip_json_ws(text, pos);
    if (pos < text.size() && text[pos] == ',') {
      ++pos;
      continue;
    }
    if (pos < text.size() && text[pos] == '}') {
      ++pos;
      break;
    }
    error = "Invalid object separator in voice metadata: " + path;
    return false;
  }
  return true;
}

std::string describe_voice_warnings(uint32_t warnings) {
  std::vector<std::string> messages;
  if ((warnings & (1u << 0)) != 0) {
    messages.push_back(
        "under 3 seconds of speech; 5 to 8 seconds clones better");
  }
  if ((warnings & (1u << 1)) != 0) {
    messages.push_back("long recording; every request will be slower");
  }
  if ((warnings & (1u << 2)) != 0) {
    messages.push_back(
        "possible sound before the first or after the last word");
  }
  if ((warnings & (1u << 3)) != 0) {
    messages.push_back("some word timings may be off");
  }
  if ((warnings & (1u << 4)) != 0) {
    messages.push_back("transcript may not match the recording");
  }
  if ((warnings & (1u << 5)) != 0) {
    messages.push_back("recording appears noisy");
  }
  if ((warnings & (1u << 6)) != 0) {
    messages.push_back("recording appears band-limited, like a phone call");
  }
  if ((warnings & (1u << 7)) != 0) {
    messages.push_back("recording has a lot of echo");
  }

  std::ostringstream out;
  for (size_t i = 0; i < messages.size(); ++i) {
    if (i > 0) {
      out << "; ";
    }
    out << messages[i];
  }
  return out.str();
}

bool valid_voice_name(const std::string &name) {
  return !name.empty() && name != "." && name != ".." &&
         name.find('/') == std::string::npos &&
         name.find('\\') == std::string::npos;
}

/**
 * @brief Collects audio from the libneutts callback and publishes it at real
 * time pace on its own thread.
 */
class StreamPublisher {
public:
  StreamPublisher(
      rclcpp::Publisher<audio_common_msgs::msg::AudioStamped>::SharedPtr
          publisher,
      rclcpp::Clock::SharedPtr clock,
      std::shared_ptr<GoalHandleTTS> goal_handle, int chunk_size,
      std::string frame_id, const std::atomic<bool> *stop_worker)
      : publisher_(std::move(publisher)), clock_(std::move(clock)),
        goal_handle_(std::move(goal_handle)), chunk_size_(chunk_size),
        frame_id_(std::move(frame_id)), stop_worker_(stop_worker) {
    thread_ = std::thread(&StreamPublisher::publish_loop, this);
  }

  ~StreamPublisher() { finish(); }

  static int audio_callback(const float *samples, size_t n_samples,
                            void *user) {
    return static_cast<StreamPublisher *>(user)->on_audio(samples, n_samples);
  }

  int on_audio(const float *samples, size_t n_samples) {
    if (samples == nullptr || n_samples == 0) {
      return should_stop() ? 0 : 1;
    }
    if (should_stop()) {
      return 0;
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (failed_ || stopped_ || canceled_) {
        return 0;
      }
      pending_.insert(pending_.end(), samples, samples + n_samples);
    }
    cv_.notify_one();
    return 1;
  }

  void fail() {
    failed_ = true;
    cv_.notify_all();
  }

  void finish() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      finished_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  bool canceled() const { return canceled_.load(); }
  bool stopped() const { return stopped_.load(); }

private:
  bool should_stop() {
    if (stop_worker_ != nullptr && stop_worker_->load()) {
      stopped_ = true;
      return true;
    }
    if (goal_handle_ != nullptr && goal_handle_->is_canceling()) {
      canceled_ = true;
      return true;
    }
    return canceled_.load() || stopped_.load() || failed_.load();
  }

  void publish_loop() {
    const auto period = std::chrono::nanoseconds(
        static_cast<int64_t>(1e9 * static_cast<double>(chunk_size_) /
                             static_cast<double>(NEUTTS_SAMPLE_RATE)));

    while (true) {
      std::vector<float> samples;
      bool final_chunk = false;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] {
          return pending_.size() >= static_cast<size_t>(chunk_size_) ||
                 finished_ || failed_ || stopped_ || canceled_;
        });

        if (failed_ || stopped_ || canceled_) {
          return;
        }
        if (stop_worker_ != nullptr && stop_worker_->load()) {
          stopped_ = true;
          return;
        }
        if (goal_handle_ != nullptr && goal_handle_->is_canceling()) {
          canceled_ = true;
          return;
        }

        if (pending_.size() >= static_cast<size_t>(chunk_size_)) {
          samples.assign(pending_.begin(),
                         pending_.begin() + static_cast<size_t>(chunk_size_));
          pending_.erase(pending_.begin(),
                         pending_.begin() + static_cast<size_t>(chunk_size_));
          final_chunk = finished_ && pending_.empty();
        } else if (finished_) {
          if (pending_.empty()) {
            return;
          }
          samples.assign(pending_.begin(), pending_.end());
          samples.resize(static_cast<size_t>(chunk_size_), 0.0f);
          pending_.clear();
          final_chunk = true;
        } else {
          continue;
        }
      }

      publish_chunk(samples);
      if (final_chunk) {
        return;
      }
      std::this_thread::sleep_for(period);
    }
  }

  void publish_chunk(const std::vector<float> &samples) {
    auto msg = audio_common_msgs::msg::AudioStamped();
    msg.header.stamp = clock_->now();
    msg.header.frame_id = frame_id_;
    msg.audio.audio_data.float32_data = samples;
    msg.audio.info.channels = 1;
    msg.audio.info.chunk = chunk_size_;
    msg.audio.info.format = 1;
    msg.audio.info.rate = NEUTTS_SAMPLE_RATE;

    auto feedback = std::make_shared<TTS::Feedback>();
    feedback->audio = msg;

    publisher_->publish(msg);
    try {
      goal_handle_->publish_feedback(feedback);
    } catch (const std::exception &) {
      // The goal may have become invalid while closing down; keep going.
    }
  }

  rclcpp::Publisher<audio_common_msgs::msg::AudioStamped>::SharedPtr publisher_;
  rclcpp::Clock::SharedPtr clock_;
  std::shared_ptr<GoalHandleTTS> goal_handle_;
  int chunk_size_;
  std::string frame_id_;
  const std::atomic<bool> *stop_worker_;

  std::mutex mutex_;
  std::condition_variable cv_;
  std::vector<float> pending_;
  bool finished_{false};
  std::atomic<bool> failed_{false};
  std::atomic<bool> canceled_{false};
  std::atomic<bool> stopped_{false};
  std::thread thread_;
};

} // namespace

NeuttsNode::NeuttsNode() : rclcpp_lifecycle::LifecycleNode("neutts_node") {

  this->declare_parameter<int>("chunk", 512);
  this->declare_parameter<std::string>("frame_id", "");

  this->declare_parameter<std::string>("model.repo",
                                       "unileon-robotics/neutts-mini-1");
  this->declare_parameter<std::string>("model.backbone_filename",
                                       "neutts-backbone-q8_0.gguf");
  this->declare_parameter<std::string>("model.backbone_path", "");
  this->declare_parameter<std::string>("model.decoder_filename",
                                       "neutts-decoder-q8_0.gguf");
  this->declare_parameter<std::string>("model.decoder_path", "");
  this->declare_parameter<std::string>("model.encoder_filename",
                                       "neutts-voice-encoder-q8_0.gguf");
  this->declare_parameter<std::string>("model.encoder_path", "");
  this->declare_parameter<std::string>("model.data_dir", "");
  this->declare_parameter<std::string>("model.voices_dir", "");
  this->declare_parameter<int>("model.n_threads", 0);
  this->declare_parameter<bool>("model.telemetry", false);

  this->declare_parameter<std::string>("voice.name", "arthur");
  this->declare_parameter<std::string>("voice.path", "");
  this->declare_parameter<std::string>("voice.transcript", "");
  this->declare_parameter<std::string>("voice.language", "");

  this->declare_parameter<int64_t>("synthesis.seed", -1);
  this->declare_parameter<bool>("synthesis.sentences", true);

  this->declare_parameter<bool>("cloning.enabled", false);
  this->declare_parameter<std::string>("cloning.save_dir",
                                       "~/.cache/neutts/voices");
}

NeuttsNode::~NeuttsNode() {
  this->stop_worker();

  this->clone_service_.reset();
  this->action_server_.reset();
  this->player_pub_.reset();

  std::lock_guard<std::mutex> lock(this->model_mutex_);
  if (this->voice_ != nullptr) {
    neutts_voice_close(this->voice_);
    this->voice_ = nullptr;
  }
  if (this->model_ != nullptr) {
    neutts_model_close(this->model_);
    this->model_ = nullptr;
  }
}

rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
NeuttsNode::on_configure(const rclcpp_lifecycle::State &) {

  RCLCPP_INFO(get_logger(), "[%s] Configuring...", this->get_name());

  this->get_parameter("chunk", this->chunk_);
  this->get_parameter("frame_id", this->frame_id_);

  if (this->chunk_ <= 0) {
    RCLCPP_ERROR(get_logger(), "Invalid chunk size: %d (must be > 0)",
                 this->chunk_);
    return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
        CallbackReturn::FAILURE;
  }

  std::string model_repo;
  std::string backbone_filename;
  std::string decoder_filename;
  std::string encoder_filename;

  this->get_parameter("model.repo", model_repo);
  this->get_parameter("model.backbone_filename", backbone_filename);
  this->get_parameter("model.decoder_filename", decoder_filename);
  this->get_parameter("model.encoder_filename", encoder_filename);
  this->get_parameter("model.backbone_path", this->backbone_path_);
  this->get_parameter("model.decoder_path", this->decoder_path_);
  this->get_parameter("model.encoder_path", this->encoder_path_);
  this->get_parameter("model.data_dir", this->data_dir_);
  this->get_parameter("model.voices_dir", this->voices_dir_);
  this->get_parameter("model.n_threads", this->n_threads_);
  this->get_parameter("model.telemetry", this->telemetry_);

  this->get_parameter("voice.name", this->voice_name_);
  this->get_parameter("voice.path", this->voice_param_path_);
  this->get_parameter("voice.transcript", this->voice_transcript_);
  this->get_parameter("voice.language", this->voice_language_);

  this->get_parameter("synthesis.seed", this->seed_);
  this->get_parameter("synthesis.sentences", this->sentences_);

  this->get_parameter("cloning.enabled", this->cloning_enabled_);
  this->get_parameter("cloning.save_dir", this->cloning_save_dir_);

  const std::string vendor_share = get_package_share("neutts_vendor");
  if (this->data_dir_.empty()) {
    this->data_dir_ = vendor_share + "/neutts-data";
  } else {
    this->data_dir_ = expand_user(this->data_dir_);
  }
  if (this->voices_dir_.empty()) {
    this->voices_dir_ = vendor_share + "/voices";
  } else {
    this->voices_dir_ = expand_user(this->voices_dir_);
  }

  this->backbone_path_ = expand_user(this->backbone_path_);
  this->decoder_path_ = expand_user(this->decoder_path_);
  this->encoder_path_ = expand_user(this->encoder_path_);
  this->voice_param_path_ = expand_user(this->voice_param_path_);
  this->cloning_save_dir_ = expand_user(this->cloning_save_dir_);

  if (!file_exists(this->data_dir_)) {
    RCLCPP_ERROR(get_logger(), "NeuTTS text data directory not found: %s",
                 this->data_dir_.c_str());
    return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
        CallbackReturn::FAILURE;
  }

  const bool backbone_downloaded = this->backbone_path_.empty();
  if (this->backbone_path_.empty()) {
    this->backbone_path_ = download_model(model_repo, backbone_filename);
  }
  if (this->decoder_path_.empty()) {
    this->decoder_path_ = download_model(model_repo, decoder_filename);
  }

  if (this->backbone_path_.empty() || !file_exists(this->backbone_path_) ||
      this->decoder_path_.empty() || !file_exists(this->decoder_path_)) {
    RCLCPP_ERROR(get_logger(),
                 "NeuTTS model files unavailable (repo='%s', backbone='%s', "
                 "decoder='%s'); set model.backbone_path and "
                 "model.decoder_path to local files or check model.repo",
                 model_repo.c_str(), this->backbone_path_.c_str(),
                 this->decoder_path_.c_str());
    return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
        CallbackReturn::FAILURE;
  }

  const bool use_builtin_voice = this->voice_param_path_.empty();

  std::map<std::string, BuiltinVoice> builtin_voices;
  if (use_builtin_voice && !this->voices_dir_.empty()) {
    const std::string metadata_path =
        (std::filesystem::path(this->voices_dir_) / "voices.json").string();
    if (file_exists(metadata_path)) {
      std::string metadata_error;
      if (!load_builtin_voices(metadata_path, builtin_voices, metadata_error)) {
        RCLCPP_WARN(get_logger(), "%s", metadata_error.c_str());
      }
    }
  }

  BuiltinVoice builtin_info;
  bool has_builtin_info = false;
  if (use_builtin_voice) {
    const auto builtin_it = builtin_voices.find(this->voice_name_);
    if (builtin_it != builtin_voices.end()) {
      builtin_info = builtin_it->second;
      has_builtin_info = true;
    }
  }

  if (use_builtin_voice) {
    if (!valid_voice_name(this->voice_name_)) {
      RCLCPP_ERROR(get_logger(), "Invalid built-in voice name: '%s'",
                   this->voice_name_.c_str());
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }
    this->resolved_voice_path_ = (std::filesystem::path(this->voices_dir_) /
                                  (this->voice_name_ + ".mtv"))
                                     .string();
    if (!has_builtin_info) {
      RCLCPP_ERROR(get_logger(),
                   "Unknown built-in voice '%s' (no entry in %s/voices.json)",
                   this->voice_name_.c_str(), this->voices_dir_.c_str());
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }
  } else {
    this->resolved_voice_path_ = this->voice_param_path_;
  }

  if (!file_exists(this->resolved_voice_path_)) {
    RCLCPP_ERROR(get_logger(),
                 "Voice file not found: %s (set voice.path or voice.name)",
                 this->resolved_voice_path_.c_str());
    return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
        CallbackReturn::FAILURE;
  }

  if (this->voice_transcript_.empty() && has_builtin_info) {
    this->voice_transcript_ = builtin_info.transcript;
  }
  if (this->voice_transcript_.empty()) {
    RCLCPP_ERROR(get_logger(),
                 "voice.transcript is required for a custom voice file");
    return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
        CallbackReturn::FAILURE;
  }

  if (this->voice_language_.empty()) {
    this->voice_language_ =
        has_builtin_info ? builtin_info.language : std::string("en");
  }

  if (has_builtin_info && !builtin_info.replaced_by.empty()) {
    RCLCPP_WARN(get_logger(),
                "Built-in voice '%s' is deprecated; use '%s' instead",
                this->voice_name_.c_str(), builtin_info.replaced_by.c_str());
  }

  if (is_japanese_language(this->voice_language_)) {
    const std::filesystem::path backbone_dir =
        std::filesystem::path(this->backbone_path_).parent_path();
    const std::filesystem::path japanese_dir = backbone_dir / "japanese";
    const bool dictionary_present =
        file_exists((japanese_dir / "sys.dic").string()) ||
        file_exists(
            (std::filesystem::path(this->data_dir_) / "japanese" / "sys.dic")
                .string());
    if (!dictionary_present) {
      if (!backbone_downloaded) {
        RCLCPP_ERROR(
            get_logger(),
            "Japanese needs the japanese/ dictionary beside '%s' or in "
            "model.data_dir",
            this->backbone_path_.c_str());
        return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
            CallbackReturn::FAILURE;
      }
      for (const std::string &file : kJapaneseDictionaryFiles) {
        if (download_model(model_repo, file).empty()) {
          RCLCPP_ERROR(get_logger(),
                       "Failed to download Japanese dictionary from %s",
                       model_repo.c_str());
          return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
              CallbackReturn::FAILURE;
        }
      }
      if (!file_exists((japanese_dir / "sys.dic").string())) {
        RCLCPP_ERROR(get_logger(),
                     "Japanese dictionary was not installed beside '%s'",
                     this->backbone_path_.c_str());
        return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
            CallbackReturn::FAILURE;
      }
    }
  }

  if (this->cloning_enabled_) {
    if (this->encoder_path_.empty()) {
      this->encoder_path_ = download_model(model_repo, encoder_filename);
    }
    if (this->encoder_path_.empty() || !file_exists(this->encoder_path_)) {
      RCLCPP_ERROR(get_logger(),
                   "Voice cloning is enabled but the voice encoder is "
                   "unavailable (repo='%s', filename='%s')",
                   model_repo.c_str(), encoder_filename.c_str());
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }
  }

  RCLCPP_INFO(get_logger(), "[%s] Configured (voice=%s, language=%s)",
              this->get_name(), this->resolved_voice_path_.c_str(),
              this->voice_language_.c_str());

  return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
      CallbackReturn::SUCCESS;
}

rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
NeuttsNode::on_activate(const rclcpp_lifecycle::State &) {

  RCLCPP_INFO(get_logger(), "[%s] Activating...", this->get_name());

  {
    std::lock_guard<std::mutex> lock(this->model_mutex_);

    neutts_options options = neutts_options_default();
    options.n_threads = this->n_threads_;
    options.data_dir = this->data_dir_.c_str();
    options.telemetry = this->telemetry_ ? 1 : 0;

    neutts_model *model = nullptr;
    const neutts_status model_status =
        neutts_model_open(this->backbone_path_.c_str(),
                          this->decoder_path_.c_str(), &options, &model);
    if (model_status != NEUTTS_OK) {
      const char *last_error = neutts_last_error();
      RCLCPP_ERROR(get_logger(), "Failed to open NeuTTS model: %s",
                   last_error != nullptr ? last_error : "unknown error");
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }

    if (neutts_supports_language(model, this->voice_language_.c_str()) == 0) {
      RCLCPP_ERROR(get_logger(), "Unsupported language: '%s'",
                   this->voice_language_.c_str());
      neutts_model_close(model);
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }

    neutts_voice *voice = nullptr;
    uint32_t warnings = 0;
    const neutts_status voice_status =
        neutts_voice_open_ex(model, this->resolved_voice_path_.c_str(),
                             this->voice_transcript_.c_str(),
                             this->voice_language_.c_str(), &voice, &warnings);
    if (voice_status != NEUTTS_OK) {
      const char *last_error = neutts_last_error();
      RCLCPP_ERROR(get_logger(), "Failed to open voice '%s': %s",
                   this->resolved_voice_path_.c_str(),
                   last_error != nullptr ? last_error : "unknown error");
      neutts_model_close(model);
      return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
          CallbackReturn::FAILURE;
    }

    if (warnings != 0) {
      RCLCPP_WARN(get_logger(), "Voice warnings: %s",
                  describe_voice_warnings(warnings).c_str());
    }

    this->model_ = model;
    this->voice_ = voice;
  }

  RCLCPP_INFO(get_logger(), "Using NeuTTS %s", neutts_version());

  this->player_pub_ =
      this->create_publisher<audio_common_msgs::msg::AudioStamped>(
          "audio", rclcpp::SensorDataQoS());

  this->action_server_ = rclcpp_action::create_server<TTS>(
      this, "say", std::bind(&NeuttsNode::handle_goal, this, _1, _2),
      std::bind(&NeuttsNode::handle_cancel, this, _1),
      std::bind(&NeuttsNode::handle_accepted, this, _1));

  if (this->cloning_enabled_) {
    this->clone_service_ = this->create_service<neutts_msgs::srv::CloneVoice>(
        "clone_voice",
        std::bind(&NeuttsNode::handle_clone_voice, this, _1, _2));
  } else {
    this->clone_service_.reset();
  }

  {
    std::lock_guard<std::mutex> lock(this->goal_queue_lock_);
    this->stop_worker_ = false;
  }

  this->worker_ = std::thread(&NeuttsNode::worker_loop, this);

  RCLCPP_INFO(get_logger(), "[%s] Activated", this->get_name());

  return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
      CallbackReturn::SUCCESS;
}

rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
NeuttsNode::on_deactivate(const rclcpp_lifecycle::State &) {

  RCLCPP_INFO(get_logger(), "[%s] Deactivating...", this->get_name());

  this->stop_worker();

  this->clone_service_.reset();
  this->action_server_.reset();
  this->player_pub_.reset();

  {
    std::lock_guard<std::mutex> lock(this->model_mutex_);
    if (this->voice_ != nullptr) {
      neutts_voice_close(this->voice_);
      this->voice_ = nullptr;
    }
    if (this->model_ != nullptr) {
      neutts_model_close(this->model_);
      this->model_ = nullptr;
    }
  }

  RCLCPP_INFO(get_logger(), "[%s] Deactivated", this->get_name());

  return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
      CallbackReturn::SUCCESS;
}

rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
NeuttsNode::on_cleanup(const rclcpp_lifecycle::State &) {

  RCLCPP_INFO(get_logger(), "[%s] Cleaning up...", this->get_name());
  this->stop_worker();
  RCLCPP_INFO(get_logger(), "[%s] Cleaned up", this->get_name());

  return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
      CallbackReturn::SUCCESS;
}

rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
NeuttsNode::on_shutdown(const rclcpp_lifecycle::State &) {

  RCLCPP_INFO(get_logger(), "[%s] Shutting down...", this->get_name());

  this->stop_worker();
  this->clone_service_.reset();
  this->action_server_.reset();
  this->player_pub_.reset();

  {
    std::lock_guard<std::mutex> lock(this->model_mutex_);
    if (this->voice_ != nullptr) {
      neutts_voice_close(this->voice_);
      this->voice_ = nullptr;
    }
    if (this->model_ != nullptr) {
      neutts_model_close(this->model_);
      this->model_ = nullptr;
    }
  }

  RCLCPP_INFO(get_logger(), "[%s] Shut down", this->get_name());

  return rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::
      CallbackReturn::SUCCESS;
}

rclcpp_action::GoalResponse
NeuttsNode::handle_goal(const rclcpp_action::GoalUUID &uuid,
                        std::shared_ptr<const TTS::Goal> goal) {
  (void)uuid;

  if (goal->text.empty()) {
    RCLCPP_WARN(this->get_logger(), "Rejected TTS goal with empty text");
    return rclcpp_action::GoalResponse::REJECT;
  }

  return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
}

rclcpp_action::CancelResponse
NeuttsNode::handle_cancel(const std::shared_ptr<GoalHandleTTS> goal_handle) {
  RCLCPP_INFO(this->get_logger(), "Canceling TTS...");
  (void)goal_handle;
  return rclcpp_action::CancelResponse::ACCEPT;
}

void NeuttsNode::handle_accepted(
    const std::shared_ptr<GoalHandleTTS> goal_handle) {

  std::unique_lock<std::mutex> lock(this->goal_queue_lock_);

  if (this->stop_worker_) {
    lock.unlock();

    auto result = std::make_shared<TTS::Result>();
    result->text = goal_handle->get_goal()->text;

    try {
      goal_handle->abort(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to abort goal: %s", e.what());
    }
    return;
  }

  this->goal_queue_.push(goal_handle);
  this->goal_queue_cv_.notify_one();
}

void NeuttsNode::worker_loop() {
  while (true) {
    std::shared_ptr<GoalHandleTTS> goal_handle;

    {
      std::unique_lock<std::mutex> lock(this->goal_queue_lock_);
      this->goal_queue_cv_.wait(lock, [this] {
        return this->stop_worker_.load() || !this->goal_queue_.empty();
      });

      if (this->stop_worker_) {
        return;
      }

      goal_handle = this->goal_queue_.front();
      this->goal_queue_.pop();
    }

    if (goal_handle->is_canceling()) {
      auto result = std::make_shared<TTS::Result>();
      result->text = goal_handle->get_goal()->text;

      try {
        goal_handle->canceled(result);
      } catch (const std::exception &e) {
        RCLCPP_WARN(this->get_logger(), "Failed to cancel goal: %s", e.what());
      }
      continue;
    }

    this->execute_callback(goal_handle);
  }
}

void NeuttsNode::stop_worker() {
  {
    std::lock_guard<std::mutex> lock(this->goal_queue_lock_);
    this->stop_worker_ = true;
  }
  this->goal_queue_cv_.notify_all();

  if (this->worker_.joinable()) {
    this->worker_.join();
  }

  std::queue<std::shared_ptr<GoalHandleTTS>> pending_goals;
  {
    std::lock_guard<std::mutex> lock(this->goal_queue_lock_);
    std::swap(pending_goals, this->goal_queue_);
  }

  while (!pending_goals.empty()) {
    auto goal_handle = pending_goals.front();
    pending_goals.pop();

    if (goal_handle == nullptr || !goal_handle->is_active()) {
      continue;
    }

    auto result = std::make_shared<TTS::Result>();
    result->text = goal_handle->get_goal()->text;

    try {
      if (goal_handle->is_canceling()) {
        goal_handle->canceled(result);
      } else {
        goal_handle->abort(result);
      }
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to abort pending goal: %s",
                  e.what());
    }
  }
}

uint64_t NeuttsNode::resolve_seed() {
  if (this->seed_ >= 0) {
    return static_cast<uint64_t>(this->seed_);
  }

  std::random_device rd;
  const uint64_t high = static_cast<uint64_t>(rd());
  const uint64_t low = static_cast<uint64_t>(rd());
  const uint64_t time_seed = static_cast<uint64_t>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return (high << 32) ^ low ^ time_seed;
}

void NeuttsNode::execute_callback(
    const std::shared_ptr<GoalHandleTTS> goal_handle) {

  const auto goal = goal_handle->get_goal();
  const std::string text = goal->text;

  auto result = std::make_shared<TTS::Result>();
  result->text = text;

  if (this->player_pub_ == nullptr) {
    RCLCPP_ERROR(this->get_logger(), "Audio publisher is not available");
    try {
      goal_handle->abort(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to abort goal: %s", e.what());
    }
    return;
  }

  StreamPublisher publisher(this->player_pub_, this->get_clock(), goal_handle,
                            this->chunk_, this->frame_id_, &this->stop_worker_);

  neutts_status status = NEUTTS_OK;
  std::string error;
  bool cut_short = false;
  bool canceled = false;
  bool stopped = false;

  {
    std::lock_guard<std::mutex> lock(this->model_mutex_);
    if (this->model_ == nullptr || this->voice_ == nullptr) {
      error = "NeuTTS model is not loaded";
    } else {
      neutts_stream_options options = neutts_stream_options_default();
      options.sentences = this->sentences_ ? 1 : 0;

      neutts_audio *audio = nullptr;
      status = neutts_synthesize_stream_ex(
          this->model_, this->voice_, text.c_str(),
          this->voice_language_.c_str(), this->resolve_seed(), &options,
          &StreamPublisher::audio_callback, nullptr, nullptr, &publisher,
          &audio);

      if (status != NEUTTS_OK) {
        const char *last_error = neutts_last_error();
        error = last_error != nullptr ? last_error : "unknown synthesis error";
      }
      if (audio != nullptr) {
        if (neutts_audio_cut_short(audio) != 0) {
          cut_short = true;
        }
        neutts_audio_free(audio);
      }
    }
    canceled = publisher.canceled() || goal_handle->is_canceling();
    stopped = publisher.stopped() || this->stop_worker_.load();
  }

  if (canceled) {
    publisher.fail();
    publisher.finish();
    try {
      goal_handle->canceled(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to cancel goal: %s", e.what());
    }
    return;
  }

  if (stopped) {
    publisher.fail();
    publisher.finish();
    try {
      goal_handle->abort(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to abort goal: %s", e.what());
    }
    return;
  }

  if (!error.empty() || status != NEUTTS_OK) {
    publisher.fail();
    publisher.finish();
    if (error.empty()) {
      error = "NeuTTS synthesis failed";
    }
    RCLCPP_ERROR(this->get_logger(), "Error while generating audio: %s",
                 error.c_str());
    try {
      goal_handle->abort(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to abort goal: %s", e.what());
    }
    return;
  }

  publisher.finish();

  if (cut_short) {
    RCLCPP_WARN(this->get_logger(),
                "Audio stopped at the 30 s limit; split the text into shorter "
                "requests");
  }

  if (goal_handle->is_canceling()) {
    try {
      goal_handle->canceled(result);
    } catch (const std::exception &e) {
      RCLCPP_WARN(this->get_logger(), "Failed to cancel goal: %s", e.what());
    }
    return;
  }

  try {
    goal_handle->succeed(result);
  } catch (const std::exception &e) {
    RCLCPP_WARN(this->get_logger(), "Failed to succeed goal: %s", e.what());

    if (goal_handle->is_canceling()) {
      try {
        goal_handle->canceled(result);
      } catch (const std::exception &cancel_error) {
        RCLCPP_WARN(this->get_logger(), "Failed to cancel goal: %s",
                    cancel_error.what());
      }
    }
  }
}

void NeuttsNode::handle_clone_voice(
    const std::shared_ptr<neutts_msgs::srv::CloneVoice::Request> request,
    std::shared_ptr<neutts_msgs::srv::CloneVoice::Response> response) {

  response->success = false;
  response->warnings = 0;

  if (request->temporary && !request->activate) {
    response->message = "temporary requires activate=true";
    return;
  }

  std::string language = request->language;
  if (language.empty()) {
    language = this->voice_language_;
  }
  if (request->transcript.empty()) {
    response->message = "transcript is required";
    return;
  }

  WavData wav;
  if (!request->samples.empty()) {
    if (request->sample_rate < 8000 || request->sample_rate > 192000) {
      response->message =
          "samples require a sample_rate between 8000 and 192000 Hz";
      return;
    }
    wav.sample_rate = request->sample_rate;
    wav.samples.assign(request->samples.begin(), request->samples.end());
  } else {
    const std::string audio_path = expand_user(request->audio_path);
    if (audio_path.empty()) {
      response->message = "audio_path or samples is required";
      return;
    }
    std::string wav_error;
    if (!load_wav_mono(audio_path, wav, wav_error)) {
      response->message = wav_error;
      return;
    }
  }

  std::string output_path;
  if (request->temporary) {
    const auto now =
        std::chrono::steady_clock::now().time_since_epoch().count();
    output_path = (std::filesystem::temp_directory_path() /
                   ("neutts_voice_" + std::to_string(now) + ".mtv"))
                      .string();
  } else if (!request->output_path.empty()) {
    output_path = expand_user(request->output_path);
  } else {
    if (!valid_voice_name(request->name)) {
      response->message =
          "name is required when output_path is empty, and must not contain "
          "path separators";
      return;
    }
    output_path = (std::filesystem::path(this->cloning_save_dir_) /
                   (request->name + ".mtv"))
                      .string();
  }

  const std::filesystem::path output_file(output_path);
  if (output_file.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(output_file.parent_path(), ec);
    if (ec) {
      response->message = "Cannot create output directory: " + ec.message();
      return;
    }
  }

  if (!file_exists(this->encoder_path_)) {
    response->message =
        "Voice encoder not found at '" + this->encoder_path_ + "'";
    return;
  }

  std::lock_guard<std::mutex> lock(this->model_mutex_);
  if (this->model_ == nullptr) {
    response->message = "NeuTTS model is not loaded";
    return;
  }
  if (neutts_supports_language(this->model_, language.c_str()) == 0) {
    response->message = "Unsupported language: " + language;
    return;
  }

  uint32_t warnings = 0;
  const neutts_status status = neutts_voice_create_ex(
      this->model_, this->encoder_path_.c_str(), wav.samples.data(),
      wav.samples.size(), wav.sample_rate, request->transcript.c_str(),
      language.c_str(), output_path.c_str(), &warnings);

  if (status != NEUTTS_OK) {
    const char *last_error = neutts_last_error();
    response->message =
        last_error != nullptr ? last_error : "Failed to create voice";
    if (request->temporary) {
      std::error_code ec;
      std::filesystem::remove(output_path, ec);
    }
    return;
  }

  bool activated = false;
  uint32_t open_warnings = 0;
  std::string activation_error;
  if (request->activate) {
    neutts_voice *new_voice = nullptr;
    const neutts_status open_status = neutts_voice_open_ex(
        this->model_, output_path.c_str(), request->transcript.c_str(),
        language.c_str(), &new_voice, &open_warnings);
    if (open_status == NEUTTS_OK) {
      if (this->voice_ != nullptr) {
        neutts_voice_close(this->voice_);
      }
      this->voice_ = new_voice;
      this->resolved_voice_path_ =
          request->temporary ? std::string() : output_path;
      this->voice_transcript_ = request->transcript;
      this->voice_language_ = language;
      activated = true;
    } else {
      const char *last_error = neutts_last_error();
      activation_error =
          last_error != nullptr ? last_error : "Failed to open cloned voice";
    }
  }

  if (request->temporary) {
    std::error_code ec;
    std::filesystem::remove(output_path, ec);
  }

  if (request->activate && !activated) {
    response->message =
        "Cloned voice created but could not be activated: " + activation_error;
    return;
  }

  response->success = true;
  response->warnings = warnings | open_warnings;
  if (request->temporary) {
    response->voice_path.clear();
    response->message = "Cloned voice ready in memory (not saved)";
  } else {
    response->voice_path = output_path;
    response->message = "Cloned voice saved to " + output_path;
  }
  if (response->warnings != 0) {
    response->message +=
        " (warnings: " + describe_voice_warnings(response->warnings) + ")";
  }
}

} // namespace neutts_ros
