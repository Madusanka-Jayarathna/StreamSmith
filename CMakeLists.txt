# Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
# Use of this source code is governed by the MIT license.

cmake_minimum_required(VERSION 3.21)

project(StreamSmith)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_GUI "Build the Slint GUI application" ON)

add_subdirectory(libs)
add_subdirectory(main)

if(BUILD_GUI)
    add_subdirectory(gui)
endif()
