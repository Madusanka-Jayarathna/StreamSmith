// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class DownloaderCore {
public:
    enum class DownloadMode {
        HighestQuality,
        VideoOnly,
        AudioOnly,
        CustomCombine
    };

    struct StreamInfo {
        size_t          id{0};
        std::string     formatID;
        std::string     extension;
        std::string     resolutionOrBitRate;
        int             height{0};
        int             bitRate{0};
        int64_t         sizeBytes{0};

        std::string getSize() const;
        std::string formatLabel(bool isVideo) const;
    };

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
    static DownloadResult download(
        const DownloadRequest& request,
        const OutputCallback& onLine = nullptr,
        bool includeStderr = false);
    static bool parseProgressPercent(const std::string& line, float& outProgress);
};
