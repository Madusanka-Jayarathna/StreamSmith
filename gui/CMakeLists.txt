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

set(GUI_SOURCES
    main.cpp
    controllers/DownloaderController.cpp
)

if (APPLE)
    list(APPEND GUI_SOURCES platform/FileDialog_mac.mm)
else()
    list(APPEND GUI_SOURCES platform/FileDialog_other.cpp)
endif()

add_executable(streamsmith-gui
    ${GUI_SOURCES}
)

slint_target_sources(streamsmith-gui
    ui/MainWindow.slint
)

target_link_libraries(streamsmith-gui PRIVATE
    libs
    Slint::Slint
)

if (APPLE)
    target_link_libraries(streamsmith-gui PRIVATE "-framework AppKit")
elseif (WIN32)
    target_link_libraries(streamsmith-gui PRIVATE ole32 shell32)
endif()

target_include_directories(streamsmith-gui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/libs
)

target_compile_features(streamsmith-gui PRIVATE cxx_std_20)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(streamsmith-gui PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>
    )
endif()

if (APPLE)
    set_target_properties(streamsmith-gui PROPERTIES
        MACOSX_BUNDLE FALSE
    )
elseif (WIN32)
    set_target_properties(streamsmith-gui PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()
