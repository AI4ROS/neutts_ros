cmake_minimum_required(VERSION 3.10)
project(neutts_vendor)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(ExternalProject)
find_package(ament_cmake REQUIRED)

option(NEUTTS_VENDOR_JAPANESE "Build the Japanese text front-end (Open JTalk)"
       ON)
option(NEUTTS_VENDOR_CHINESE "Build the Chinese text front-end" ON)
option(NEUTTS_VENDOR_GGML_NATIVE "Build ggml for the local CPU only"
       OFF)
set(NEUTTS_VENDOR_TAG "v2.1.0" CACHE STRING
    "neuphonic/neutts git tag or commit")
set(NEUTTS_VENDOR_BUILD_TYPE "${CMAKE_BUILD_TYPE}" CACHE STRING
    "Build type for libneutts (Release when empty)")
if(NOT NEUTTS_VENDOR_BUILD_TYPE)
  set(NEUTTS_VENDOR_BUILD_TYPE Release)
endif()

set(NEUTTS_INSTALL_DIR ${CMAKE_CURRENT_BINARY_DIR}/neutts-install)
set(NEUTTS_SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/neutts-src)
set(NEUTTS_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/neutts-build)

set(NEUTTS_EXTRA_CMAKE_ARGS
  -DNEUTTS_SHARED=ON
  -DNEUTTS_CLI=OFF
  -DNEUTTS_TESTS=OFF
  -DNEUTTS_TELEMETRY_DEFAULT=-1
  -DNEUTTS_TELEMETRY_URL=
  -DNEUTTS_CHINESE=${NEUTTS_VENDOR_CHINESE}
  -DNEUTTS_JAPANESE=${NEUTTS_VENDOR_JAPANESE}
  -DGGML_NATIVE=${NEUTTS_VENDOR_GGML_NATIVE}
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
  list(APPEND NEUTTS_EXTRA_CMAKE_ARGS
    -DGGML_CPU_ARM_ARCH=armv8.2-a+dotprod+fp16)
endif()

# Build libneutts as a shared library. The runtime's CMake fetches its pinned
# ggml and ICU sources; the ggml git submodule is left empty on purpose so the
# pinned tarball with SHA-256 verification is used instead.
ExternalProject_Add(neutts_external
  GIT_REPOSITORY https://github.com/neuphonic/neutts.git
  GIT_TAG ${NEUTTS_VENDOR_TAG}
  GIT_SHALLOW TRUE
  GIT_SUBMODULES ""
  SOURCE_DIR ${NEUTTS_SOURCE_DIR}
  BINARY_DIR ${NEUTTS_BINARY_DIR}
  SOURCE_SUBDIR runtime
  UPDATE_COMMAND ""
  CMAKE_ARGS
    -DCMAKE_INSTALL_PREFIX=${NEUTTS_INSTALL_DIR}
    -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_BUILD_TYPE=${NEUTTS_VENDOR_BUILD_TYPE}
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    ${NEUTTS_EXTRA_CMAKE_ARGS}
  BUILD_COMMAND
    ${CMAKE_COMMAND} --build <BINARY_DIR> --config ${NEUTTS_VENDOR_BUILD_TYPE}
    --parallel
  INSTALL_COMMAND
    ${CMAKE_COMMAND} --install <BINARY_DIR> --config
    ${NEUTTS_VENDOR_BUILD_TYPE}
  BUILD_BYPRODUCTS ${NEUTTS_INSTALL_DIR}/lib/libneutts.so
)

add_library(neutts_lib INTERFACE)
add_dependencies(neutts_lib neutts_external)

target_include_directories(neutts_lib
  INTERFACE
    $<BUILD_INTERFACE:${NEUTTS_INSTALL_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_directories(neutts_lib
  INTERFACE
    $<BUILD_INTERFACE:${NEUTTS_INSTALL_DIR}/lib>
    $<INSTALL_INTERFACE:lib>
)

target_link_libraries(neutts_lib INTERFACE neutts)

# Install the built library, header and runtime data
install(
  FILES ${NEUTTS_INSTALL_DIR}/include/neutts.h
  DESTINATION include
)

install(
  FILES ${NEUTTS_INSTALL_DIR}/lib/libneutts.so
  DESTINATION lib
)

install(
  DIRECTORY ${NEUTTS_INSTALL_DIR}/share/neutts-data
  DESTINATION share/${PROJECT_NAME}
)

# Built-in stock voices (.mtv) and their metadata from the pinned upstream tree
install(
  DIRECTORY ${NEUTTS_SOURCE_DIR}/neutts/voices
  DESTINATION share/${PROJECT_NAME}
)

# Upstream license and notices for the vendored runtime and stock voices
install(
  FILES ${NEUTTS_SOURCE_DIR}/LICENSE
  DESTINATION share/${PROJECT_NAME}/licenses
  RENAME NeuTTS-LICENSE
)

install(
  FILES ${NEUTTS_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
  DESTINATION share/${PROJECT_NAME}/licenses
)

install(
  TARGETS neutts_lib
  EXPORT export_neutts
)

ament_export_include_directories(include)
ament_export_targets(export_neutts)
ament_export_libraries(neutts)

ament_package()
