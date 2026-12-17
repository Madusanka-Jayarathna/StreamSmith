// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "libDownloader/public/DownloaderCoreTypes.h"

class DownloaderCore {
public:
    using DownloadMode = DownloaderCoreTypes::DownloadMode;
    using StreamInfo = DownloaderCoreTypes::StreamInfo;

    struct AnalysisResult {
        bool                    success{false};
        bool                    usedImpersonate{false};
        std::string             title;
        std::string             errorMessage;
        std::vector<StreamInfo> videoFormats;
        std::vector<StreamInfo> audioFormats;
    };

    struct DownloadRequest {
        std::string  url;
        std::string  downloadDir;
        DownloadMode mode{DownloadMode::HighestQuality};
        std::string  videoFormatId;
        std::string  audioFormatId;
        bool         useImpersonate{false};
    };

    struct DownloadResult {
        bool        success{false};
        std::string errorMessage;
    };

    using OutputCallback = std::function<void(const std::string& line)>;

    DownloaderCore() = delete;

    static bool isValidUrlSyntax(const std::string& url);
    static AnalysisResult analyzeUrl(const std::string& url);
    static DownloadResult download(const DownloadRequest& request, const OutputCallback& onLine = nullptr, bool includeStderr = false);
    static bool parseProgressPercent(const std::string& line, float& outProgress);
};
