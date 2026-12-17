// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "libConverter/public/ConverterApp.h"
#include "libUtils/public/Utils.h"

ConverterApp::ConverterApp( void ) :
    _mediaFile(""),
    _mediaDir(""),
    _originalFile{},
    _targetFile{}
{
    //
}

void
ConverterApp::run() {
    showProductTitle();
    getFilePath();
    if(!analyzeMediaFile())
        return;

    showMediaInfo(_originalFile, false);
    if (!getTargetMediaInfo()) {
        return;
    }
    showMediaInfo(_targetFile, true);
    runConversion();
    return;
}

bool
ConverterApp::runConversion(){
    const auto result = ConverterCore::convert(
        _mediaDir,
        _targetFile,
        _originalFile.fileName,
        [](const std::string& line) {
            std::cout << line << '\n' << std::flush;
        },
        false);

    if (result.success) {
        std::cout << "\nSTATUS    : Conversion Complete! Output: " << result.outputPath << "\n";
    } else {
        std::cout << "\nERROR     : Conversion Failed! (" << result.errorMessage << ")\n";
    }
    return result.success;
}

bool
ConverterApp::getTargetMediaInfo(){
    const auto& containers = ConverterCore::supportedContainers();

    const auto selectOption = [](const std::string& prompt, const std::vector<std::string>& options) {
        for (std::size_t index = 0; index < options.size(); ++index) {
            std::cout << index << " - " << options[index] << "\n";
        }

        int selection = -1;
        while (true) {
            if (Utils::isNumeric(Utils::getUserInput(prompt), selection) && selection >= 0 && static_cast<std::size_t>(selection) < options.size()) {
                return options[static_cast<std::size_t>(selection)];
            }
            std::cout << "ERROR     : Invalid selection. Please re-enter\n\n";
        }
    };

    const auto selectInteger = [](const std::string& prompt, int minimum, int maximum) {
        int selection = 0;
        while (true) {
            if (Utils::isNumeric(Utils::getUserInput(prompt), selection) && selection >= minimum && selection <= maximum) {
                return selection;
            }
            std::cout << "ERROR     : Invalid selection. Please re-enter\n\n";
        }
    };

    const auto selectDimension = [](const std::string& prompt, int64_t originalDimension) {
        const bool hasDefault = (originalDimension >= 2 && originalDimension <= 5000);
        const int64_t evenDefault = hasDefault ? (originalDimension & ~1LL) : -1;

        while (true) {
            const std::string input = Utils::getUserInput(prompt, hasDefault);
            if (input.empty() && hasDefault) {
                return evenDefault;
            }

            int dimension = 0;
            if (Utils::isNumeric(input, dimension) && dimension >= 2 && dimension <= 5000 && (dimension % 2 == 0)) {
                return static_cast<int64_t>(dimension);
            }
            std::cout << "ERROR     : Invalid dimension. Please enter an even value from 2 to 5000";
            if (hasDefault) {
                std::cout << ", or leave blank to keep " << evenDefault;
            }
            std::cout << "\n\n";
        }
    };

    std::vector<std::string> containerNames;
    containerNames.reserve(containers.size());
    for (const auto& container : containers) {
        containerNames.push_back(container.name);
    }

    const std::string containerType = selectOption("Select Required Output Type: ", containerNames);
    const auto* container = ConverterCore::findContainer(containerType);
    if (!container) {
        return false;
    }

    ConverterCore::PlanRequest planReq;
    planReq.mediaDir = _mediaDir;
    planReq.original = _originalFile;
    planReq.containerName = container->name;

    if (_originalFile.hasVStream && !container->videoCodecs.empty()) {
        planReq.videoCodec = selectOption("Select Required Video Codec: ", container->videoCodecs);
    }

    if (_originalFile.hasAStream) {
        planReq.audioCodec = selectOption("Select Required Audio Codec: ", container->audioCodecs);
    } else {
        planReq.audioCodec = "No audio";
    }

    const bool hasTargetVideo = _originalFile.hasVStream && !planReq.videoCodec.empty();
    const bool hasTargetAudio = _originalFile.hasAStream && planReq.audioCodec != "No audio";

    if (!hasTargetVideo && !hasTargetAudio) {
        std::cout << "ERROR     : Selected container/options produce no compatible video or audio streams.\n\n";
        return false;
    }

    if (hasTargetVideo) {
        planReq.videoCompression = selectInteger("Select Required Video Compression (0 - highest quality, 100 - highest compression): ", 0, 100);
        const int64_t defaultW = (_originalFile.width >= 2 && _originalFile.width <= 5000) ? (_originalFile.width & ~1LL) : -1;
        const int64_t defaultH = (_originalFile.height >= 2 && _originalFile.height <= 5000) ? (_originalFile.height & ~1LL) : -1;
        const std::string wPrompt = defaultW > 0
            ? "Select Required Video Width (default " + std::to_string(defaultW) + "): "
            : "Select Required Video Width (even, 2-5000): ";
        const std::string hPrompt = defaultH > 0
            ? "Select Required Video Height (default " + std::to_string(defaultH) + "): "
            : "Select Required Video Height (even, 2-5000): ";

        planReq.width = selectDimension(wPrompt, _originalFile.width);
        planReq.height = selectDimension(hPrompt, _originalFile.height);
    }

    if (hasTargetAudio) {
        planReq.audioCompression = selectInteger("Select Required Audio Compression (0 - highest quality, 100 - lowest bitrate): ", 0, 100);
    }

    const auto planResult = ConverterCore::buildTargetPlan(planReq);
    if (!planResult.success) {
        std::cout << "ERROR     : " << planResult.errorMessage << "\n\n";
        return false;
    }

    _targetFile = planResult.target;
    return true;
}

void
ConverterApp::showProductTitle(){
    std::cout << "\n";
    std::cout << "--------------------------------------------------" << "\n";
    std::cout << "                  Converter                       " << "\n";    
    std::cout << "--------------------------------------------------" << "\n\n";
}

void
ConverterApp::showMediaInfo(const MediaInfo& info, bool isTarget) {
    const char* vImplLabel = isTarget ? "\tvEncoder: " : "\tvDecoder: ";
    const char* aImplLabel = isTarget ? "\taEncoder: " : "\taDecoder: ";
    const std::string resStr = (info.width > 0 && info.height > 0)
        ? (std::to_string(info.width) + "x" + std::to_string(info.height))
        : "N/A";

    std::cout << "\n";
    std::cout << "Media Information     : " << info.fileName
              << "\tDuration: " << info.duration << " s"
              << "\tFileSize: " << Utils::formatBytes(info.size)
              << "\tResolution: " << resStr << "\n";
    if(info.hasVStream) {
        std::cout << "Video Stream - vCodec : " << info.vCodec
                  << vImplLabel << info.vDecoder
                  << "\tvBitRate: " << info.vBitRate << " kbps"
                  << "\tvSize: " << Utils::formatBytes(info.vSize)
                  << "\tResolution: " << resStr << "\n";
    }
    if(info.hasAStream) {
        std::cout << "Audio Stream - aCodec : " << info.aCodec
                  << aImplLabel << info.aDecoder
                  << "\taBitRate: " << info.aBitRate << " kbps"
                  << "\taSize: " << Utils::formatBytes(info.aSize) << "\n\n";
    }
}

void
ConverterApp::getFilePath() {
    const std::string msg = "Enter Media Dir (default: pwd): ";
    bool success = false;
    std::string inStr;
    while(!success) {
        inStr = Utils::getUserInput(msg, true);
        if(inStr.empty()) {
            inStr = std::filesystem::current_path().string();
        }

        success = Utils::analyzePath(inStr);
        if(!success) {
            std::cout << "ERROR     : Invalid Dir: " << inStr << std::endl << std::endl;
        } else {
            std::cout << "STATUS    : Media Directory Selected: " << inStr << std::endl << std::endl;
        }
    }
    _mediaDir = inStr;

    success = false;
    const std::string fileNamePrompt = "Enter File Name: ";
    while(!success) {
        inStr = Utils::getUserInput(fileNamePrompt);
        success = Utils::analyzeFile((std::filesystem::path(_mediaDir) / inStr).string());
        if(!success) {
            std::cout << "ERROR     : Invalid Media File: " << inStr << std::endl << std::endl;
        } else {
            std::cout << "STATUS    : Media File Selected: " << inStr << std::endl << std::endl;
            _mediaFile = inStr;
        }
    }
}

bool
ConverterApp::analyzeMediaFile(){
    _originalFile = MediaInfo{};
    _targetFile = MediaInfo{};

    if (_mediaFile.empty()) {
        std::cout << "ERROR     : Invalid File: " << _mediaFile << "\n";
        return false;
    }

    const std::string mediaPath = (std::filesystem::path(_mediaDir) / _mediaFile).string();
    const auto analysis = ConverterCore::analyzeFile(mediaPath);
    if (!analysis.success) {
        std::cout << "ERROR     : " << analysis.errorMessage << "\n";
        return false;
    }

    _originalFile = analysis.info;
    return true;
}