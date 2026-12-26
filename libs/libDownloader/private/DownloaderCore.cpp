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

namespace {
std::string getJsonString(const json& obj, const char* key, const std::string& fallback = "") {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& value = obj[key];
    if (value.is_string()) {
        return value.get<std::string>();
    }
    return fallback;
}

int getJsonInt(const json& obj, const char* key, int fallback = 0) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& value = obj[key];
    if (value.is_number_integer() || value.is_number_unsigned()) {
        return value.get<int>();
    }
    if (value.is_number_float()) {
        return static_cast<int>(value.get<double>());
    }
    return fallback;
}

int64_t getJsonInt64(const json& obj, const char* key, int64_t fallback = 0) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& value = obj[key];
    if (value.is_number_integer() || value.is_number_unsigned()) {
        return value.get<int64_t>();
    }
    if (value.is_number_float()) {
        return static_cast<int64_t>(value.get<double>());
    }
    return fallback;
}

double getJsonDouble(const json& obj, const char* key, double fallback = 0.0) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& value = obj[key];
    if (value.is_number()) {
        return value.get<double>();
    }
    return fallback;
}

std::string toLowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

bool isAudioOnlyExtension(const std::string& ext) {
    const std::string lower = toLowerCopy(ext);
    return lower == "mp3" || lower == "m4a" || lower == "aac" ||
           lower == "opus" || lower == "ogg" || lower == "oga" ||
           lower == "wav" || lower == "flac" || lower == "wma";
}

std::string extractErrorLine(const std::string& output) {
    std::string lastError;
    std::string lastLine;
    size_t start = 0;
    while (start < output.size()) {
        size_t end = output.find_first_of("\r\n", start);
        if (end == std::string::npos) {
            end = output.size();
        }
        std::string line = output.substr(start, end - start);
        if (!line.empty()) {
            lastLine = line;
            if (line.find("ERROR:") != std::string::npos) {
                lastError = line;
            }
        }
        start = end + 1;
    }
    return lastError.empty() ? lastLine : lastError;
}
} // namespace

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

    auto [exitCode, jsonOutput] = Utils::executeCommandStreaming(
        baseCommand + " " + quotedUrl, {}, true);
    std::string firstError;
    if (exitCode == 0 && !jsonOutput.empty()) {
        result.usedImpersonate = false;
    } else {
        firstError = extractErrorLine(jsonOutput);
        std::tie(exitCode, jsonOutput) = Utils::executeCommandStreaming(
            baseCommand + " --impersonate firefox " + quotedUrl, {}, true);
        if (exitCode == 0 && !jsonOutput.empty()) {
            result.usedImpersonate = true;
        }
    }

    if (exitCode != 0 || jsonOutput.empty()) {
        const std::string detail = extractErrorLine(jsonOutput);
        if (!detail.empty()) {
            result.errorMessage = detail;
        } else if (!firstError.empty()) {
            result.errorMessage = firstError;
        } else {
            result.errorMessage = "Unable to extract media information from URL.";
        }
        return result;
    }

    try {
        const size_t jsonStart = jsonOutput.find('{');
        if (jsonStart == std::string::npos) {
            result.errorMessage = "Failed to parse media metadata from yt-dlp.";
            return result;
        }
        json parsedData = json::parse(jsonOutput.substr(jsonStart));

        std::vector<const json*> formatsToInspect;
        bool usingTopLevelFallback = false;
        if (parsedData.contains("formats") && parsedData["formats"].is_array() &&
            !parsedData["formats"].empty()) {
            formatsToInspect.reserve(parsedData["formats"].size());
            for (const auto& fmt : parsedData["formats"]) {
                if (fmt.is_object()) {
                    formatsToInspect.push_back(&fmt);
                }
            }
        } else if (parsedData.is_object() &&
                   (parsedData.contains("format_id") || parsedData.contains("url"))) {
            formatsToInspect.push_back(&parsedData);
            usingTopLevelFallback = true;
        }

        if (formatsToInspect.empty()) {
            result.errorMessage = "No downloadable formats found in media metadata.";
            return result;
        }

        std::vector<StreamInfo> muxedAudioFallback;
        size_t uniqueID = 1;

        for (const json* fmtPtr : formatsToInspect) {
            const json& fmt = *fmtPtr;
            std::string ext = getJsonString(fmt, "ext", "N/A");
            std::string formatId = getJsonString(fmt, "format_id", "");
            if (formatId.empty()) {
                if (usingTopLevelFallback) {
                    formatId = (ext != "N/A" && !ext.empty()) ? ext : "best";
                } else {
                    continue;
                }
            }
            const std::string vcodec = getJsonString(fmt, "vcodec", "");
            const std::string acodec = getJsonString(fmt, "acodec", "");

            int64_t sizeBytes = getJsonInt64(fmt, "filesize", 0);
            if (sizeBytes <= 0) {
                sizeBytes = getJsonInt64(fmt, "filesize_approx", 0);
            }

            bool hasVideo = (!vcodec.empty() && vcodec != "none");
            bool hasAudio = (!acodec.empty() && acodec != "none");
            bool unknownGeneric = false;

            if (!hasVideo && !hasAudio) {
                if (vcodec.empty() && acodec.empty()) {
                    // Direct links from yt-dlp's generic extractor often omit or null out codecs.
                    if (isAudioOnlyExtension(ext)) {
                        hasAudio = true;
                    } else {
                        hasVideo = true;
                        unknownGeneric = true;
                    }
                } else if (vcodec.empty() && acodec == "none") {
                    hasVideo = true;
                } else if (acodec.empty() && vcodec == "none") {
                    hasAudio = true;
                }
            }

            if (hasVideo) {
                StreamInfo vInfo;
                vInfo.id = uniqueID;
                vInfo.formatID = formatId;
                vInfo.extension = ext;
                vInfo.sizeBytes = sizeBytes;
                vInfo.height = getJsonInt(fmt, "height", 0);
                vInfo.bitRate = static_cast<int>(getJsonDouble(fmt, "tbr", 0.0));
                vInfo.resolutionOrBitRate = (vInfo.height > 0)
                    ? std::to_string(vInfo.height) + "p"
                    : getJsonString(fmt, "format_note", "N/A");
                result.videoFormats.push_back(std::move(vInfo));
            }

            if (hasAudio || unknownGeneric) {
                StreamInfo aInfo;
                aInfo.id = uniqueID;
                aInfo.formatID = formatId;
                aInfo.extension = ext;
                aInfo.sizeBytes = sizeBytes;

                int abr = static_cast<int>(getJsonDouble(fmt, "abr", 0.0));
                if (abr == 0) {
                    abr = static_cast<int>(getJsonDouble(fmt, "tbr", 0.0));
                }
                aInfo.bitRate = abr;
                aInfo.resolutionOrBitRate = std::to_string(abr) + " kbps";

                if (hasAudio && !hasVideo) {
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

        result.title = getJsonString(parsedData, "title", "");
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
