// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ConverterCoreTypes {

struct MediaInfo {
    double       duration{0};
    std::int64_t vBitRate{-1};
    std::int64_t aBitRate{-1};
    std::int64_t vSize{-1};
    std::int64_t aSize{-1};
    std::int64_t crf{0};
    std::int64_t width{-1};
    std::int64_t height{-1};
    std::int64_t size{-1};
    bool         hasVStream{false};
    bool         hasAStream{false};
    std::string  fileName;
    std::string  vDecoder;
    std::string  vCodec;
    std::string  aDecoder;
    std::string  aCodec;
};

struct ContainerOptions {
    std::string              name;
    std::string              extension;
    std::vector<std::string> videoCodecs;
    std::vector<std::string> audioCodecs;
};

} // namespace ConverterCoreTypes
