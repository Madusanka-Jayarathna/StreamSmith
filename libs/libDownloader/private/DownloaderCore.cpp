// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libDownloader/public/DownloaderCore.h"
#include "libUtils/public/Utils.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <tuple>

using json = nlohmann::json;

std::string
DownloaderCoreTypes::StreamInfo::getSize() const {
    return Utils::formatBytes(sizeBytes);
}

std::string
DownloaderCoreTypes::StreamInfo::formatLabel(bool isVideo) const {
    if (isVideo) {
        return resolutionOrBitRate + " | " + extension +
               " | " + std::to_string(bitRate) + " kbps | ~" + getSize() +
               " (ID: " + formatID + ")";
    }
    return extension + " | " + resolutionOrBitRate +
           " | ~" + getSize() + " (ID: " + formatID + ")";
}

bool
DownloaderCore::isValidUrlSyntax(const std::string& url) {
    if (url.empty()) {
        return false;
    }
    return (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0);
}

DownloaderCore::AnalysisResult
DownloaderCore::analyzeUrl(const std::string& url) {
    AnalysisResult result;

    if (!isValidUrlSyntax(url)) {
        result.errorMessage = "Invalid URL (must start with http:// or https://).";
        return result;
    }

    const std::string quotedUrl = Utils::quoteShellArgument(url);
    const std::string baseCommand =
        "yt-dlp"
        " --dump-json"
        " --quiet"
        " --no-warnings"
        " --socket-timeout 15"
        " --no-playlist";

    auto [exitCode, jsonOutput] = Utils::executeCommand(baseCommand + " --impersonate firefox " + quotedUrl);
    if (exitCode == 0 && !jsonOutput.empty()) {
        result.usedImpersonate = true;
    } else {
        std::tie(exitCode, jsonOutput) = Utils::executeCommand(baseCommand + " " + quotedUrl);
    }

    if (exitCode != 0 || jsonOutput.empty()) {
        result.errorMessage = "Unable to extract media information from URL.";
        return result;
    }

    try {
        json parsedData = json::parse(jsonOutput);

        if (!parsedData.contains("formats") || !parsedData["formats"].is_array()) {
            result.errorMessage = "No downloadable formats found in media metadata.";
            return result;
        }

        std::vector<StreamInfo> muxedAudioFallback;
        size_t uniqueID = 1;

        for (const auto& fmt : parsedData["formats"]) {
            std::string formatId = fmt.value("format_id", "");
            if (formatId.empty()) {
                continue;
            }
            std::string ext = fmt.value("ext", "N/A");
            std::string vcodec = fmt.value("vcodec", "none");
            std::string acodec = fmt.value("acodec", "none");

            int64_t sizeBytes = 0;
            if (fmt.contains("filesize") && !fmt["filesize"].is_null()) {
                sizeBytes = fmt["filesize"].get<int64_t>();
            } else if (fmt.contains("filesize_approx") && !fmt["filesize_approx"].is_null()) {
                sizeBytes = fmt["filesize_approx"].get<int64_t>();
            }

            if (vcodec != "none") {
                StreamInfo vInfo;
                vInfo.id = uniqueID;
                vInfo.formatID = formatId;
                vInfo.extension = ext;
                vInfo.sizeBytes = sizeBytes;
                vInfo.height = fmt.value("height", 0);
                vInfo.bitRate = static_cast<int>(fmt.value("tbr", 0.0));
                vInfo.resolutionOrBitRate = (vInfo.height > 0)
                    ? std::to_string(vInfo.height) + "p"
                    : fmt.value("format_note", "N/A");
                result.videoFormats.push_back(std::move(vInfo));
            }

            if (acodec != "none") {
                StreamInfo aInfo;
                aInfo.id = uniqueID;
                aInfo.formatID = formatId;
                aInfo.extension = ext;
                aInfo.sizeBytes = sizeBytes;

                int abr = static_cast<int>(fmt.value("abr", 0.0));
                if (abr == 0) {
                    abr = static_cast<int>(fmt.value("tbr", 0.0));
                }
                aInfo.bitRate = abr;
                aInfo.resolutionOrBitRate = std::to_string(abr) + " kbps";

                if (vcodec == "none") {
                    result.audioFormats.push_back(std::move(aInfo));
                } else {
                    muxedAudioFallback.push_back(std::move(aInfo));
                }
            }
            ++uniqueID;
        }

        if (result.audioFormats.empty() && !muxedAudioFallback.empty()) {
            result.audioFormats = std::move(muxedAudioFallback);
        }

        if (result.videoFormats.empty() && result.audioFormats.empty()) {
            result.errorMessage = "No compatible video or audio streams found.";
            return result;
        }

        if (parsedData.contains("title") && parsedData["title"].is_string()) {
            result.title = parsedData["title"].get<std::string>();
        }
        if (result.title.empty()) {
            result.title = url;
        }

        result.success = true;
        return result;
    } catch (const json::exception&) {
        result.errorMessage = "Failed to parse media metadata from yt-dlp.";
        return result;
    }
}

DownloaderCore::DownloadResult
DownloaderCore::download(
    const DownloadRequest& request,
    const OutputCallback& onLine,
    bool includeStderr) {
    DownloadResult result;

    if (!isValidUrlSyntax(request.url)) {
        result.errorMessage = "Invalid URL: " + request.url;
        return result;
    }
    if (!Utils::analyzePath(request.downloadDir)) {
        result.errorMessage = "Invalid download directory: " + request.downloadDir;
        return result;
    }

    const std::string outTemplate =
        (std::filesystem::path(request.downloadDir) / "%(title).30s.%(ext)s").string();
    std::string command =
        "yt-dlp --newline --no-warnings --socket-timeout 15 --restrict-filenames --trim-filenames 30 ";
    if (request.useImpersonate) {
        command += "--impersonate firefox ";
    }
    command += "-o " + Utils::quoteShellArgument(outTemplate) + " ";

    switch (request.mode) {
        case DownloadMode::HighestQuality:
            command += "-f \"bestvideo+bestaudio/best\" --merge-output-format mp4 ";
            break;
        case DownloadMode::VideoOnly:
            if (request.videoFormatId.empty()) {
                result.errorMessage = "Video format ID is required for Video Only download.";
                return result;
            }
            command += "-f " + Utils::quoteShellArgument(request.videoFormatId) + " ";
            break;
        case DownloadMode::AudioOnly:
            if (request.audioFormatId.empty()) {
                result.errorMessage = "Audio format ID is required for Audio Only download.";
                return result;
            }
            command += "-f " + Utils::quoteShellArgument(request.audioFormatId) +
                       " -x --audio-format mp3 --audio-quality 192K ";
            break;
        case DownloadMode::CustomCombine:
            if (request.videoFormatId.empty() || request.audioFormatId.empty()) {
                result.errorMessage = "Both video and audio format IDs are required for Custom mode.";
                return result;
            }
            command += "-f " +
                       Utils::quoteShellArgument(request.videoFormatId + "+" + request.audioFormatId) +
                       " --merge-output-format mkv ";
            break;
    }

    command += Utils::quoteShellArgument(request.url);

    std::string lastErrorLine;
    auto [exitCode, output] = Utils::executeCommandStreaming(
        command,
        [&](const std::string& line) {
            if (!line.empty()) {
                lastErrorLine = line;
            }
            if (onLine) {
                onLine(line);
            }
        },
        includeStderr);
    (void)output;

    if (exitCode == 0) {
        result.success = true;
    } else {
        result.errorMessage = lastErrorLine.empty()
            ? "yt-dlp failed with exit code " + std::to_string(exitCode)
            : lastErrorLine;
    }
    return result;
}

bool
DownloaderCore::parseProgressPercent(const std::string& line, float& outProgress) {
    if (line.find("[download]") == std::string::npos) {
        return false;
    }
    const size_t pctPos = line.find('%');
    if (pctPos == std::string::npos || pctPos == 0) {
        return false;
    }

    size_t start = pctPos;
    while (start > 0) {
        const unsigned char ch = static_cast<unsigned char>(line[start - 1]);
        if (std::isdigit(ch) || ch == '.') {
            --start;
        } else {
            break;
        }
    }
    if (start == pctPos) {
        return false;
    }

    char* endPtr = nullptr;
    const double pct = std::strtod(line.substr(start, pctPos - start).c_str(), &endPtr);
    if (endPtr == nullptr || pct < 0.0 || pct > 100.0) {
        return false;
    }

    outProgress = static_cast<float>(std::clamp(pct / 100.0, 0.0, 1.0));
    return true;
}
