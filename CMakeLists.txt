# Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
# Use of this source code is governed by the MIT license.

cmake_minimum_required(VERSION 3.21)

project(StreamSmith VERSION 2.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(
    STREAMSMITH_VERSION="v${PROJECT_VERSION}"
    STREAMSMITH_GITHUB_REPO="Madusanka-Jayarathna/StreamSmith"
)

option(BUILD_GUI "Build the Slint GUI application" ON)

add_subdirectory(libs)
add_subdirectory(main)

if(BUILD_GUI)
    add_subdirectory(gui)
endif()
