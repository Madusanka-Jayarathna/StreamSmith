# Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
# Use of this source code is governed by the MIT license.

if (APPLE)
    enable_language(OBJCXX)
    list(APPEND CMAKE_PROGRAM_PATH "/opt/homebrew/opt/rustup/bin" "$ENV{HOME}/.cargo/bin")
endif()

find_package(Slint QUIET)
if (NOT Slint_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        Slint
        GIT_REPOSITORY https://github.com/slint-ui/slint.git
        GIT_TAG v1.19.1
        SOURCE_SUBDIR api/cpp
    )
    FetchContent_MakeAvailable(Slint)
endif()

file(GLOB_RECURSE GUI_LIBS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
)

if (APPLE)
    file(GLOB_RECURSE GUI_LIBS_OBJCXX CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/*.mm"
    )
    list(APPEND GUI_LIBS_SOURCES ${GUI_LIBS_OBJCXX})
else()
    list(FILTER GUI_LIBS_SOURCES EXCLUDE REGEX ".*_mac\\.(mm|cpp)$")
endif()

if (APPLE)
    list(FILTER GUI_LIBS_SOURCES EXCLUDE REGEX ".*_other\\.cpp$")
endif()

add_library(gui_libs STATIC ${GUI_LIBS_SOURCES})

set_target_properties(gui_libs PROPERTIES
    SLINT_EMBED_RESOURCES "embed-files"
)

slint_target_sources(gui_libs
    ${CMAKE_CURRENT_SOURCE_DIR}/../ui/MainWindow.slint
)

target_include_directories(gui_libs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/libs
)

target_link_libraries(gui_libs PUBLIC
    libs
    Slint::Slint
)

target_link_libraries(gui_libs PRIVATE
    nlohmann_json::nlohmann_json
)

if (APPLE)
    target_link_libraries(gui_libs PRIVATE "-framework AppKit")
elseif (WIN32)
    target_link_libraries(gui_libs PRIVATE ole32 shell32)
endif()

target_compile_features(gui_libs PUBLIC cxx_std_20)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(gui_libs PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>
    )
endif()
