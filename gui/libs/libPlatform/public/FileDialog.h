// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <optional>
#include <string>

class FileDialog {
public:
    FileDialog() = delete;

    static std::optional<std::string> selectDirectory(const std::string& initialDir = "");
    static std::optional<std::string> selectFile(const std::string& initialDir = "");
};
