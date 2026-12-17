// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace DownloaderCoreTypes {

enum class DownloadMode {
    HighestQuality,
    VideoOnly,
    AudioOnly,
    CustomCombine
};

struct StreamInfo {
    std::size_t id{0};
    std::string formatID;
    std::string extension;
    std::string resolutionOrBitRate;
    int height{0};
    int bitRate{0};
    std::int64_t sizeBytes{0};

    std::string getSize() const;
    std::string formatLabel(bool isVideo) const;
};

}
