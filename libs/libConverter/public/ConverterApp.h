// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <string>

#include "libConverter/public/ConverterCore.h"

class ConverterApp{
public:
    using MediaInfo = ConverterCore::MediaInfo;

public:
    ConverterApp();
    void run();

private:
    void showProductTitle();
    void getFilePath();
    bool analyzeMediaFile();
    void showMediaInfo(const MediaInfo& info, bool isTarget = false);
    bool getTargetMediaInfo();
    bool runConversion();

private:
    std::string                                     _mediaFile;
    std::string                                     _mediaDir;
    MediaInfo                                       _originalFile;
    MediaInfo                                       _targetFile;
};