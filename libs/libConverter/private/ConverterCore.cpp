// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libConverter/public/ConverterCore.h"
#include "libUtils/public/Utils.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <unordered_map>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

const std::vector<ConverterCore::ContainerOptions>&
ConverterCore::supportedContainers() {
    static const std::vector<ContainerOptions> kContainers = {
        {"MKV", "mkv", {"H.264", "HEVC", "AV1", "VP9", "MPEG2"}, {"No audio", "AAC", "MP3", "Opus"}},
        {"MP4", "mp4", {"H.264", "HEVC", "AV1", "VP9"}, {"No audio", "AAC", "MP3", "Opus"}},
        {"MP3", "mp3", {}, {"MP3"}},
        {"AAC", "aac", {}, {"AAC"}},
        {"M4A", "m4a", {}, {"AAC"}}
    };
    return kContainers;
}

const ConverterCore::ContainerOptions*
ConverterCore::findContainer(const std::string& containerName) {
    const auto& containers = supportedContainers();
    auto it = std::find_if(containers.begin(), containers.end(),
        [&containerName](const ContainerOptions& option) {
            return option.name == containerName;
        });
    return (it != containers.end()) ? &(*it) : nullptr;
}

ConverterCore::AnalysisResult
ConverterCore::analyzeFile(const std::string& filePath) {
    AnalysisResult result;

    if (!Utils::analyzeFile(filePath)) {
        result.errorMessage = "Invalid or unreadable media file: " + filePath;
        return result;
    }

    const std::filesystem::path fsPath(filePath);
    result.mediaDir = fsPath.parent_path().string();
    if (result.mediaDir.empty()) {
        result.mediaDir = std::filesystem::current_path().string();
    }
    result.info.fileName = fsPath.filename().string();

    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, filePath.c_str(), nullptr, nullptr) < 0) {
        result.errorMessage = "Could not open media file: " + filePath;
        return result;
    }

    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        result.errorMessage = "Could not retrieve stream info: " + filePath;
        avformat_close_input(&fmt);
        return result;
    }

    int videoStream = -1;
    int audioStream = -1;

    for (unsigned int i = 0; i < fmt->nb_streams; ++i) {
        if (fmt->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) {
            continue;
        }
        AVMediaType type = fmt->streams[i]->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && videoStream < 0) {
            videoStream = static_cast<int>(i);
        } else if (type == AVMEDIA_TYPE_AUDIO && audioStream < 0) {
            audioStream = static_cast<int>(i);
        }
    }

    if (videoStream < 0 && audioStream < 0) {
        result.errorMessage = "No video or audio streams found in: " + filePath;
        avformat_close_input(&fmt);
        return result;
    }

    const auto readMetadataBps = [](AVStream* stream) -> int64_t {
        if (!stream || !stream->metadata) {
            return 0;
        }
        AVDictionaryEntry* tag = av_dict_get(stream->metadata, "BPS", nullptr, AV_DICT_IGNORE_SUFFIX);
        if (tag && tag->value) {
            char* endPtr = nullptr;
            long long bps = std::strtoll(tag->value, &endPtr, 10);
            if (endPtr != tag->value && bps > 0) {
                return static_cast<int64_t>(bps);
            }
        }
        return 0;
    };

    int64_t vBitRateBps = (videoStream >= 0) ? fmt->streams[videoStream]->codecpar->bit_rate : 0;
    if (vBitRateBps <= 0 && videoStream >= 0) {
        vBitRateBps = readMetadataBps(fmt->streams[videoStream]);
    }

    int64_t aBitRateBps = (audioStream >= 0) ? fmt->streams[audioStream]->codecpar->bit_rate : 0;
    if (aBitRateBps <= 0 && audioStream >= 0) {
        aBitRateBps = readMetadataBps(fmt->streams[audioStream]);
    }

    int64_t videoSize = 0;
    int64_t audioSize = 0;
    const bool needPacketScan =
        (videoStream >= 0 && vBitRateBps <= 0) || (audioStream >= 0 && aBitRateBps <= 0);

    if (needPacketScan) {
        AVPacket* packet = av_packet_alloc();
        if (packet) {
            while (av_read_frame(fmt, packet) >= 0) {
                if (packet->stream_index == videoStream) {
                    videoSize += packet->size;
                } else if (packet->stream_index == audioStream) {
                    audioSize += packet->size;
                }
                av_packet_unref(packet);
            }
            av_packet_free(&packet);
        }
    }

    int64_t totalSize = (fmt->pb) ? avio_size(fmt->pb) : -1;
    if (totalSize <= 0) {
        std::error_code ec;
        auto fsSize = std::filesystem::file_size(fsPath, ec);
        if (!ec) {
            totalSize = static_cast<int64_t>(fsSize);
        }
    }

    const double durationSec = fmt->duration > 0
        ? static_cast<double>(fmt->duration) / AV_TIME_BASE
        : 0.0;

    result.info.size = totalSize > 0 ? totalSize : 0;

    if (videoStream >= 0) {
        AVCodecParameters* vParams = fmt->streams[videoStream]->codecpar;
        const AVCodec* vCodec = avcodec_find_decoder(vParams->codec_id);

        if (vBitRateBps <= 0 && durationSec > 0 && videoSize > 0) {
            vBitRateBps = static_cast<int64_t>((videoSize * 8.0) / durationSec);
        }
        if (videoSize <= 0 && vBitRateBps > 0 && durationSec > 0) {
            videoSize = static_cast<int64_t>((vBitRateBps / 8.0) * durationSec);
        }

        result.info.hasVStream = true;
        result.info.width = vParams->width;
        result.info.height = vParams->height;
        result.info.duration = durationSec;
        result.info.vSize = videoSize > 0 ? videoSize : 0;
        result.info.vBitRate = vBitRateBps > 0 ? (vBitRateBps / 1000) : 0;
        result.info.vDecoder = (vCodec) ? vCodec->name : "NA";
        result.info.vCodec = avcodec_get_name(vParams->codec_id);
    }

    if (audioStream >= 0) {
        AVCodecParameters* aParams = fmt->streams[audioStream]->codecpar;
        const AVCodec* aCodec = avcodec_find_decoder(aParams->codec_id);

        if (aBitRateBps <= 0 && durationSec > 0 && audioSize > 0) {
            aBitRateBps = static_cast<int64_t>((audioSize * 8.0) / durationSec);
        }
        if (audioSize <= 0 && aBitRateBps > 0 && durationSec > 0) {
            audioSize = static_cast<int64_t>((aBitRateBps / 8.0) * durationSec);
        }

        result.info.hasAStream = true;
        result.info.duration = durationSec;
        result.info.aSize = audioSize > 0 ? audioSize : 0;
        result.info.aBitRate = aBitRateBps > 0 ? (aBitRateBps / 1000) : 0;
        result.info.aDecoder = (aCodec) ? aCodec->name : "NA";
        result.info.aCodec = avcodec_get_name(aParams->codec_id);
    }

    avformat_close_input(&fmt);
    result.success = true;
    return result;
}

ConverterCore::PlanResult
ConverterCore::buildTargetPlan(const PlanRequest& request) {
    PlanResult result;

    const ContainerOptions* container = findContainer(request.containerName);
    if (!container) {
        result.errorMessage = "Unsupported container format: " + request.containerName;
        return result;
    }

    const bool hasTargetVideo =
        request.original.hasVStream && !container->videoCodecs.empty() && !request.videoCodec.empty();
    const bool hasTargetAudio =
        request.original.hasAStream && !request.audioCodec.empty() && request.audioCodec != "No audio";

    if (!hasTargetVideo && !hasTargetAudio) {
        result.errorMessage = "Selected container/options produce no compatible video or audio streams.";
        return result;
    }

    result.target.hasVStream = hasTargetVideo;
    result.target.hasAStream = hasTargetAudio;

    if (hasTargetVideo) {
        static const std::unordered_map<std::string, std::string> kVideoEncoders = {
            {"H.264", "libx264"},
            {"HEVC", "libx265"},
            {"AV1", "libsvtav1"},
            {"VP9", "libvpx-vp9"},
            {"MPEG2", "mpeg2video"}
        };
        auto vIt = kVideoEncoders.find(request.videoCodec);
        if (vIt == kVideoEncoders.end() ||
            std::find(container->videoCodecs.begin(), container->videoCodecs.end(), request.videoCodec) ==
                container->videoCodecs.end()) {
            result.errorMessage = "Video codec " + request.videoCodec + " is not supported for " + container->name;
            return result;
        }

        if (request.width < 2 || request.width > 5000 || (request.width % 2 != 0) ||
            request.height < 2 || request.height > 5000 || (request.height % 2 != 0)) {
            result.errorMessage = "Video width and height must be even values between 2 and 5000.";
            return result;
        }

        const int compression = std::clamp(request.videoCompression, 0, 100);
        result.target.vDecoder = vIt->second;
        result.target.vCodec = request.videoCodec;
        result.target.width = request.width;
        result.target.height = request.height;

        if (result.target.vDecoder == "mpeg2video") {
            result.target.crf = 1 + (compression * 30) / 100;
        } else if (result.target.vDecoder == "libvpx-vp9" || result.target.vDecoder == "libsvtav1") {
            result.target.crf = (compression * 63) / 100;
        } else {
            result.target.crf = (compression * 51) / 100;
        }

        if (request.original.vBitRate > 0) {
            result.target.vBitRate = std::max<int64_t>(1, request.original.vBitRate * (100 - compression) / 100);
        } else {
            result.target.vBitRate = 0;
        }
        result.target.vSize = (request.original.vSize > 0)
            ? (request.original.vSize * (100 - compression) / 100)
            : 0;
    }

    if (hasTargetAudio) {
        static const std::unordered_map<std::string, std::string> kAudioEncoders = {
            {"AAC", "aac"},
            {"MP3", "libmp3lame"},
            {"Opus", "libopus"}
        };
        auto aIt = kAudioEncoders.find(request.audioCodec);
        if (aIt == kAudioEncoders.end() ||
            std::find(container->audioCodecs.begin(), container->audioCodecs.end(), request.audioCodec) ==
                container->audioCodecs.end()) {
            result.errorMessage = "Audio codec " + request.audioCodec + " is not supported for " + container->name;
            return result;
        }

        const int compression = std::clamp(request.audioCompression, 0, 100);
        const int64_t baseBitRate = (request.original.aBitRate > 0) ? request.original.aBitRate : 192;
        result.target.aBitRate = std::max<int64_t>(32, (baseBitRate * (100 - compression)) / 100);
        result.target.aCodec = request.audioCodec;
        result.target.aDecoder = aIt->second;
        result.target.aSize = (request.original.duration > 0)
            ? static_cast<int64_t>((result.target.aBitRate * 1000.0 / 8.0) * request.original.duration)
            : ((request.original.aSize > 0) ? (request.original.aSize * (100 - compression) / 100) : 0);
    }

    const std::string stem = std::filesystem::path(request.original.fileName).stem().string();
    std::string candidateName = stem + "_converted." + container->extension;
    int suffix = 1;
    std::error_code ec;
    while (candidateName == request.original.fileName ||
           std::filesystem::exists(std::filesystem::path(request.mediaDir) / candidateName, ec)) {
        candidateName = stem + "_converted_" + std::to_string(suffix++) + "." + container->extension;
    }

    result.target.fileName = candidateName;
    result.target.size = (result.target.vSize > 0 ? result.target.vSize : 0) +
                         (result.target.aSize > 0 ? result.target.aSize : 0);
    result.target.duration = request.original.duration;
    result.success = true;
    return result;
}

ConverterCore::ConversionResult
ConverterCore::convert(
    const std::string& mediaDir,
    const MediaInfo& target,
    const std::string& inputFileName,
    const OutputCallback& onLine,
    bool includeStderr) {
    ConversionResult result;

    if (inputFileName.empty() || target.fileName.empty()) {
        result.errorMessage = "Input or output filename is missing.";
        return result;
    }

    const std::string inputPath = (std::filesystem::path(mediaDir) / inputFileName).string();
    const std::string outputPath = (std::filesystem::path(mediaDir) / target.fileName).string();
    const std::string inputArgument = Utils::quoteShellArgument(inputPath);
    const std::string outputArgument = Utils::quoteShellArgument(outputPath);

    std::string videoOptions;
    if (target.hasVStream) {
        const std::string scaleFilter = "scale=" +
            std::to_string(target.width) + ":" +
            std::to_string(target.height) + ":force_original_aspect_ratio=decrease,pad=" +
            std::to_string(target.width) + ":" +
            std::to_string(target.height) + ":(ow-iw)/2:(oh-ih)/2";

        videoOptions =
            "-vf " + Utils::quoteShellArgument(scaleFilter) +
            " -pix_fmt yuv420p"
            " -c:v " + Utils::quoteShellArgument(target.vDecoder);

        if (target.vDecoder == "mpeg2video") {
            videoOptions += " -q:v " + std::to_string(target.crf);
        } else if (target.vDecoder == "libvpx-vp9") {
            videoOptions += " -crf " + std::to_string(target.crf) + " -b:v 0";
        } else {
            videoOptions += " -crf " + std::to_string(target.crf);
        }
    }

    const std::string audioOptions =
        "-c:a " + Utils::quoteShellArgument(target.aDecoder) +
        " -b:a " + std::to_string(target.aBitRate) + "k";

    std::string command;
    if (target.hasVStream && target.hasAStream) {
        command = "ffmpeg -n -i " + inputArgument + " " + videoOptions + " " + audioOptions + " " + outputArgument;
    } else if (target.hasVStream) {
        command = "ffmpeg -n -i " + inputArgument + " " + videoOptions + " -an " + outputArgument;
    } else if (target.hasAStream) {
        command = "ffmpeg -n -i " + inputArgument + " -vn " + audioOptions + " " + outputArgument;
    } else {
        result.errorMessage = "No streams selected for conversion.";
        return result;
    }

    std::string lastLine;
    auto [exitCode, output] = Utils::executeCommandStreaming(
        command,
        [&](const std::string& line) {
            if (!line.empty()) {
                lastLine = line;
            }
            if (onLine) {
                onLine(line);
            }
        },
        includeStderr);
    (void)output;

    result.outputPath = outputPath;
    if (exitCode == 0) {
        result.success = true;
    } else {
        result.errorMessage = lastLine.empty()
            ? "ffmpeg failed with exit code " + std::to_string(exitCode)
            : lastLine;
    }
    return result;
}

bool
ConverterCore::parseProgressSeconds(const std::string& line, double& outSeconds) {
    const size_t pos = line.find("time=");
    if (pos == std::string::npos) {
        return false;
    }
    const size_t start = pos + 5;
    if (start + 8 > line.size()) {
        return false;
    }
    // Format: HH:MM:SS.xx
    if (line[start] == 'N') {
        return false;
    }
    int hours = 0;
    int minutes = 0;
    double seconds = 0.0;
    if (std::sscanf(line.c_str() + start, "%d:%d:%lf", &hours, &minutes, &seconds) != 3) {
        return false;
    }
    if (hours < 0 || minutes < 0 || seconds < 0.0) {
        return false;
    }
    outSeconds = hours * 3600.0 + minutes * 60.0 + seconds;
    return true;
}
