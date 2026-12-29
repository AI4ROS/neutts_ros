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

import os
from launch_ros.actions import Node
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from ament_index_python.packages import get_package_share_directory


def generate_launch_description():

    config_dir = os.path.join(get_package_share_directory("neutts_bringup"), "config")

    neutts_params_file = LaunchConfiguration("neutts_params_file")
    audio_capturer_params_file = LaunchConfiguration("audio_capturer_params_file")
    use_microphone = LaunchConfiguration("use_microphone")
    voice_name = LaunchConfiguration("voice_name")
    record_seconds = LaunchConfiguration("record_seconds")
    transcript = LaunchConfiguration("transcript")
    language = LaunchConfiguration("language")
    play_text = LaunchConfiguration("play_text")
    launch_audio_player = LaunchConfiguration("launch_audio_player")
    channels = LaunchConfiguration("channels")

    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "neutts_params_file",
                default_value=os.path.join(config_dir, "neutts_cloning_spanish.yaml"),
            ),
            DeclareLaunchArgument(
                "audio_capturer_params_file",
                default_value=os.path.join(config_dir, "audio_capturer.yaml"),
            ),
            DeclareLaunchArgument("use_microphone", default_value="true"),
            DeclareLaunchArgument("voice_name", default_value="mi_voz"),
            DeclareLaunchArgument("record_seconds", default_value="10.0"),
            DeclareLaunchArgument(
                "transcript",
                default_value=(
                    "Hola, esta es una grabación de prueba para clonar mi voz en español. "
                    "Me encanta este modelo de síntesis de voz."
                ),
            ),
            DeclareLaunchArgument("language", default_value="es"),
            DeclareLaunchArgument("play_text", default_value=""),
            DeclareLaunchArgument("launch_audio_player", default_value="true"),
            DeclareLaunchArgument("channels", default_value="1"),
            Node(
                package="neutts_ros",
                executable="neutts_node",
                name="neutts_node",
                parameters=[neutts_params_file],
                remappings=[("audio", "audio/out")],
            ),
            Node(
                package="audio_common",
                executable="audio_player_node",
                name="player_node",
                namespace="audio",
                parameters=[{"channels": channels}],
                remappings=[("audio", "out")],
                condition=IfCondition(launch_audio_player),
            ),
            Node(
                package="audio_common",
                executable="audio_capturer_node",
                name="capturer_node",
                namespace="audio",
                parameters=[audio_capturer_params_file],
                remappings=[("audio", "in")],
                condition=IfCondition(use_microphone),
            ),
            Node(
                package="neutts_demos",
                executable="clone_voice_demo_node",
                name="clone_voice_demo_node",
                parameters=[
                    {
                        "use_microphone": use_microphone,
                        "audio_topic": "/audio/in",
                        "record_seconds": record_seconds,
                        "name": voice_name,
                        "transcript": transcript,
                        "language": language,
                        "play_text": play_text,
                    }
                ],
            ),
        ]
    )
