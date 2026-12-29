cmake_minimum_required(VERSION 3.10)
project(neutts_ros)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(audio_common_msgs REQUIRED)
find_package(neutts_vendor REQUIRED)
find_package(huggingface_hub_cpp REQUIRED)
find_package(rosidl_default_generators REQUIRED)

rosidl_generate_interfaces(${PROJECT_NAME}
  srv/CloneVoice.srv
)

include_directories(include)

# neutts_node
add_executable(neutts_node
  src/neutts_main.cpp
  src/neutts_ros/neutts_node.cpp
  src/neutts_ros/wav_loader.cpp
)

rosidl_get_typesupport_target(cpp_typesupport_target
  ${PROJECT_NAME} rosidl_typesupport_cpp)

target_link_libraries(neutts_node
  rclcpp::rclcpp
  rclcpp_action::rclcpp_action
  rclcpp_lifecycle::rclcpp_lifecycle
  ament_index_cpp::ament_index_cpp
  huggingface_hub_cpp::huggingface_hub_cpp
  neutts_vendor::neutts_lib
  ${audio_common_msgs_TARGETS}
  "${cpp_typesupport_target}"
)

# Export dependencies
ament_export_dependencies(neutts_vendor)
ament_export_dependencies(huggingface_hub_cpp)

# Install
install(TARGETS
  neutts_node
  DESTINATION lib/${PROJECT_NAME}
)

# TEST
if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  find_package(ament_cmake_clang_format REQUIRED)

  ament_add_gtest(test_wav_loader
    test/test_wav_loader.cpp
    src/neutts_ros/wav_loader.cpp
  )
  target_include_directories(test_wav_loader PUBLIC include)

  ament_clang_format(CONFIG_FILE .clang-format)
endif()

ament_package()
