# Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
# Use of this source code is governed by the MIT license.

add_subdirectory(libs)

add_executable(streamsmith-gui
    main.cpp
)

target_link_libraries(streamsmith-gui PRIVATE
    gui_libs
)

target_include_directories(streamsmith-gui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs
    ${PROJECT_SOURCE_DIR}/libs
)

if (APPLE)
    set_target_properties(streamsmith-gui PROPERTIES
        MACOSX_BUNDLE FALSE
    )
elseif (WIN32)
    set_target_properties(streamsmith-gui PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()
