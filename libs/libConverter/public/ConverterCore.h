// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "libConverter/public/ConverterCoreTypes.h"

class ConverterCore {
public:
    using MediaInfo = ConverterCoreTypes::MediaInfo;
    using ContainerOptions = ConverterCoreTypes::ContainerOptions;

    struct AnalysisResult {
        bool        success{false};
        std::string errorMessage;
        std::string mediaDir;
        MediaInfo   info;
    };

    struct PlanRequest {
        std::string  mediaDir;
        MediaInfo    original;
        std::string  containerName;
        std::string  videoCodec;
        std::string  audioCodec;
        int          videoCompression{0};
        int          audioCompression{0};
        std::int64_t width{-1};
        std::int64_t height{-1};
    };

    struct PlanResult {
        bool        success{false};
        std::string errorMessage;
        MediaInfo   target;
    };

    struct ConversionResult {
        bool        success{false};
        std::string outputPath;
        std::string errorMessage;
    };

    using OutputCallback = std::function<void(const std::string& line)>;

    ConverterCore() = delete;

    static const std::vector<ContainerOptions>& supportedContainers();
    static const ContainerOptions* findContainer(const std::string& containerName);
    static AnalysisResult analyzeFile(const std::string& filePath);
    static PlanResult buildTargetPlan(const PlanRequest& request);
    static ConversionResult convert(
        const std::string& mediaDir,
        const MediaInfo& target,
        const std::string& inputFileName,
        const OutputCallback& onLine = nullptr,
        bool includeStderr = false);
    static bool parseProgressSeconds(const std::string& line, double& outSeconds);
};
