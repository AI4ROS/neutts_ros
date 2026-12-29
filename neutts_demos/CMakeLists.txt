cmake_minimum_required(VERSION 3.10)
project(neutts_demos)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)

install(PROGRAMS
  neutts_demos/clone_voice_demo_node.py
  DESTINATION lib/${PROJECT_NAME}
  RENAME clone_voice_demo_node
)

install(DIRECTORY
  samples
  DESTINATION share/${PROJECT_NAME}
)

ament_package()
