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

#ifndef NEUTTS_ROS__NEUTTS_NODE_HPP
#define NEUTTS_ROS__NEUTTS_NODE_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>

#include "audio_common_msgs/action/tts.hpp"
#include "audio_common_msgs/msg/audio_stamped.hpp"
#include "neutts_msgs/srv/clone_voice.hpp"

#include <neutts.h>

namespace neutts_ros {

using TTS = audio_common_msgs::action::TTS;
using GoalHandleTTS = rclcpp_action::ServerGoalHandle<TTS>;

/**
 * @brief ROS 2 lifecycle node exposing NeuTTS Mini 1 as a TTS action server.
 *
 * The node wraps the libneutts C API, publishes AudioStamped messages at real
 * time while speech is generated, and optionally exposes a ~/clone_voice
 * service when cloning is enabled.
 */
class NeuttsNode : public rclcpp_lifecycle::LifecycleNode {
public:
  NeuttsNode();
  ~NeuttsNode() override;

  rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
  on_configure(const rclcpp_lifecycle::State &state) override;

  rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
  on_activate(const rclcpp_lifecycle::State &state) override;

  rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
  on_deactivate(const rclcpp_lifecycle::State &state) override;

  rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
  on_cleanup(const rclcpp_lifecycle::State &state) override;

  rclcpp_lifecycle::node_interfaces::LifecycleNodeInterface::CallbackReturn
  on_shutdown(const rclcpp_lifecycle::State &state) override;

private:
  neutts_model *model_{nullptr};
  neutts_voice *voice_{nullptr};
  std::mutex model_mutex_;

  int chunk_{512};
  std::string frame_id_;

  std::string backbone_path_;
  std::string decoder_path_;
  std::string encoder_path_;
  std::string data_dir_;
  std::string voices_dir_;
  int n_threads_{0};
  bool telemetry_{false};

  std::string voice_name_;
  std::string voice_param_path_;
  std::string voice_transcript_;
  std::string voice_language_;
  std::string resolved_voice_path_;

  int64_t seed_{-1};
  bool sentences_{true};

  bool cloning_enabled_{false};
  std::string cloning_save_dir_;

  std::queue<std::shared_ptr<GoalHandleTTS>> goal_queue_;
  std::mutex goal_queue_lock_;
  std::condition_variable goal_queue_cv_;
  std::atomic<bool> stop_worker_{false};
  std::thread worker_;

  rclcpp::Publisher<audio_common_msgs::msg::AudioStamped>::SharedPtr
      player_pub_;
  rclcpp_action::Server<TTS>::SharedPtr action_server_;
  rclcpp::Service<neutts_msgs::srv::CloneVoice>::SharedPtr clone_service_;

  rclcpp_action::GoalResponse
  handle_goal(const rclcpp_action::GoalUUID &uuid,
              std::shared_ptr<const TTS::Goal> goal);

  rclcpp_action::CancelResponse
  handle_cancel(const std::shared_ptr<GoalHandleTTS> goal_handle);

  void handle_accepted(const std::shared_ptr<GoalHandleTTS> goal_handle);

  void execute_callback(const std::shared_ptr<GoalHandleTTS> goal_handle);

  void worker_loop();

  void stop_worker();

  uint64_t resolve_seed();

  void handle_clone_voice(
      const std::shared_ptr<neutts_msgs::srv::CloneVoice::Request> request,
      std::shared_ptr<neutts_msgs::srv::CloneVoice::Response> response);
};

} // namespace neutts_ros

#endif
