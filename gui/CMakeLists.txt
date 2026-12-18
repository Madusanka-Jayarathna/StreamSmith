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
    option(BUILD_MACOS_BUNDLE "Build StreamSmith GUI as a macOS .app bundle" OFF)
    if (BUILD_MACOS_BUNDLE)
        set(MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/StreamSmith.icns")
        set_source_files_properties(${MACOS_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        target_sources(streamsmith-gui PRIVATE ${MACOS_ICON})
        set_target_properties(streamsmith-gui PROPERTIES
            OUTPUT_NAME "StreamSmith"
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_BUNDLE_NAME "StreamSmith"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.madusanka.streamsmith"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_COPYRIGHT "Copyright (c) 2026 Madusanka Jayarathna"
            MACOSX_BUNDLE_ICON_FILE "StreamSmith.icns"
        )
    else()
        set_target_properties(streamsmith-gui PROPERTIES
            MACOSX_BUNDLE FALSE
        )
    endif()
elseif (WIN32)
    target_sources(streamsmith-gui PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/StreamSmith.rc
    )
    set_target_properties(streamsmith-gui PROPERTIES
        OUTPUT_NAME "StreamSmith"
        WIN32_EXECUTABLE TRUE
    )
    if (MSVC)
        target_link_options(streamsmith-gui PRIVATE "/ENTRY:mainCRTStartup")
    endif()
endif()
