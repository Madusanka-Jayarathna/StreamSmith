// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "libConverter/public/ConverterApp.h"
#include "libUtils/public/Utils.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
}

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
    std::string command;

    const std::string inputPath = (std::filesystem::path(_mediaDir) / _originalFile.fileName).string();
    const std::string outputPath = (std::filesystem::path(_mediaDir) / _targetFile.fileName).string();
    const std::string inputArgument = Utils::quoteShellArgument(inputPath);
    const std::string outputArgument = Utils::quoteShellArgument(outputPath);

    std::string videoOptions;
    if (_targetFile.hasVStream) {
        const std::string scaleFilter = "scale=" +
            std::to_string(_targetFile.width) + ":" +
            std::to_string(_targetFile.height) + ":force_original_aspect_ratio=decrease,pad=" +
            std::to_string(_targetFile.width) + ":" +
            std::to_string(_targetFile.height) + ":(ow-iw)/2:(oh-ih)/2";

        videoOptions =
            "-vf " + Utils::quoteShellArgument(scaleFilter) +
            " -pix_fmt yuv420p"
            " -c:v " + Utils::quoteShellArgument(_targetFile.vDecoder);

        if (_targetFile.vDecoder == "mpeg2video") {
            videoOptions += " -q:v " + std::to_string(_targetFile.crf);
        } else if (_targetFile.vDecoder == "libvpx-vp9") {
            videoOptions += " -crf " + std::to_string(_targetFile.crf) + " -b:v 0";
        } else {
            videoOptions += " -crf " + std::to_string(_targetFile.crf);
        }
    }

    const std::string audioOptions =
        "-c:a " + Utils::quoteShellArgument(_targetFile.aDecoder) +
        " -b:a " + std::to_string(_targetFile.aBitRate) + "k";

    if (_targetFile.hasVStream && _targetFile.hasAStream) {
        command = "ffmpeg -n -i " + inputArgument + " " + videoOptions + " " + audioOptions + " " + outputArgument;
    } else if (_targetFile.hasVStream) {
        command = "ffmpeg -n -i " + inputArgument + " " + videoOptions + " -an " + outputArgument;
    } else if (_targetFile.hasAStream) {
        command = "ffmpeg -n -i " + inputArgument + " -vn " + audioOptions + " " + outputArgument;
    } else {
        std::cout << "ERROR     : No streams selected for conversion.\n";
        return false;
    }

    auto [exitCode, output] = Utils::executeCommand(command, true);
    (void)output;

    const bool success = (exitCode == 0);
    if (success) {
        std::cout << "\nSTATUS    : Conversion Complete! Output: " << outputPath << "\n";
    } else {
        std::cout << "\nERROR     : Conversion Failed!\n";
    }
    return success;
}

bool
ConverterApp::getTargetMediaInfo(){
    struct ContainerOptions {
        std::string name;
        std::string extension;
        std::vector<std::string> videoCodecs;
        std::vector<std::string> audioCodecs;
    };

    const std::vector<ContainerOptions> containers = {
        {"MKV", "mkv", {"H.264", "HEVC", "AV1", "VP9", "MPEG2"}, {"No audio", "AAC", "MP3", "Opus"}},
        {"MP4", "mp4", {"H.264", "HEVC", "AV1", "VP9"}, {"No audio", "AAC", "MP3", "Opus"}},
        {"MP3", "mp3", {}, {"MP3"}},
        {"AAC", "aac", {}, {"AAC"}},
        {"M4A", "m4a", {}, {"AAC"}}
    };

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
    const auto container = std::find_if(containers.begin(), containers.end(),
        [&containerType](const ContainerOptions& option) {
            return option.name == containerType;
        });

    if (container == containers.end()) {
        return false;
    }

    std::string vCodecType;
    if (_originalFile.hasVStream && !container->videoCodecs.empty()) {
        vCodecType = selectOption("Select Required Video Codec: ", container->videoCodecs);
    }

    std::string aCodecType = "No audio";
    if (_originalFile.hasAStream) {
        aCodecType = selectOption("Select Required Audio Codec: ", container->audioCodecs);
    }
    _targetFile.hasVStream = _originalFile.hasVStream && !vCodecType.empty();
    _targetFile.hasAStream = _originalFile.hasAStream && aCodecType != "No audio";

    if(!_targetFile.hasAStream && !_targetFile.hasVStream) {
        std::cout << "ERROR     : Selected container/options produce no compatible video or audio streams.\n\n";
        return false;
    }

    // Video options
    if(_targetFile.hasVStream) {
        const int compression = selectInteger("Select Required Video Compression (0 - highest quality, 100 - highest compression): ", 0, 100);
        const std::unordered_map<std::string, std::string> videoEncoders = {
            {"H.264", "libx264"}, {"HEVC", "libx265"}, {"AV1", "libsvtav1"},
            {"VP9", "libvpx-vp9"}, {"MPEG2", "mpeg2video"}
        };
        _targetFile.vDecoder = videoEncoders.at(vCodecType);

        if (_targetFile.vDecoder == "mpeg2video") {
            // mpeg2video uses -q:v 1..31 (lower is higher quality)
            _targetFile.crf = 1 + (compression * 30) / 100;
        } else if (_targetFile.vDecoder == "libvpx-vp9" || _targetFile.vDecoder == "libsvtav1") {
            _targetFile.crf = (compression * 63) / 100;
        } else {
            _targetFile.crf = (compression * 51) / 100;
        }

        const int64_t defaultW = (_originalFile.width >= 2 && _originalFile.width <= 5000) ? (_originalFile.width & ~1LL) : -1;
        const int64_t defaultH = (_originalFile.height >= 2 && _originalFile.height <= 5000) ? (_originalFile.height & ~1LL) : -1;
        const std::string wPrompt = defaultW > 0
            ? "Select Required Video Width (default " + std::to_string(defaultW) + "): "
            : "Select Required Video Width (even, 2-5000): ";
        const std::string hPrompt = defaultH > 0
            ? "Select Required Video Height (default " + std::to_string(defaultH) + "): "
            : "Select Required Video Height (even, 2-5000): ";

        _targetFile.width = selectDimension(wPrompt, _originalFile.width);
        _targetFile.height = selectDimension(hPrompt, _originalFile.height);
        _targetFile.vCodec = vCodecType;

        if (_originalFile.vBitRate > 0) {
            _targetFile.vBitRate = std::max<int64_t>(1, _originalFile.vBitRate * (100 - compression) / 100);
        } else {
            _targetFile.vBitRate = 0;
        }
        _targetFile.vSize = (_originalFile.vSize > 0)
            ? (_originalFile.vSize * (100 - compression) / 100)
            : 0;
    }

    // Audio options
    if(_targetFile.hasAStream) {
        const int compression = selectInteger("Select Required Audio Compression (0 - highest quality, 100 - lowest bitrate): ", 0, 100);
        const int64_t baseBitRate = (_originalFile.aBitRate > 0) ? _originalFile.aBitRate : 192;
        _targetFile.aBitRate = std::max<int64_t>(32, (baseBitRate * (100 - compression)) / 100);
        _targetFile.aCodec = aCodecType;
        _targetFile.aSize = (_originalFile.duration > 0)
            ? static_cast<int64_t>((_targetFile.aBitRate * 1000.0 / 8.0) * _originalFile.duration)
            : ((_originalFile.aSize > 0) ? (_originalFile.aSize * (100 - compression) / 100) : 0);

        const std::unordered_map<std::string, std::string> audioEncoders = {
            {"AAC", "aac"}, {"MP3", "libmp3lame"}, {"Opus", "libopus"}
        };
        _targetFile.aDecoder = audioEncoders.at(aCodecType);
    }

    // Generate a non-colliding output filename based on input stem
    const std::string stem = std::filesystem::path(_originalFile.fileName).stem().string();
    std::string candidateName = stem + "_converted." + container->extension;
    int suffix = 1;
    std::error_code ec;
    while (candidateName == _originalFile.fileName ||
           std::filesystem::exists(std::filesystem::path(_mediaDir) / candidateName, ec)) {
        candidateName = stem + "_converted_" + std::to_string(suffix++) + "." + container->extension;
    }

    _targetFile.fileName = candidateName;
    _targetFile.size = (_targetFile.vSize > 0 ? _targetFile.vSize : 0) +
                       (_targetFile.aSize > 0 ? _targetFile.aSize : 0);
    _targetFile.duration = _originalFile.duration;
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

    _originalFile.fileName = _mediaFile;
    const std::string mediaPath = (std::filesystem::path(_mediaDir) / _mediaFile).string();

    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, mediaPath.c_str(), nullptr, nullptr) < 0) {
        std::cout << "ERROR     : Could not open media file: " << mediaPath << "\n";
        return false;
    }

    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        std::cout << "ERROR     : Could not retrieve stream info: " << mediaPath << "\n";
        avformat_close_input(&fmt);
        return false;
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

    if(videoStream < 0 && audioStream < 0) {
        std::cout << "ERROR     : No video or audio streams found in: " << mediaPath << "\n";
        avformat_close_input(&fmt);
        return false;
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
    const bool needPacketScan = (videoStream >= 0 && vBitRateBps <= 0) || (audioStream >= 0 && aBitRateBps <= 0);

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
        auto fsSize = std::filesystem::file_size(mediaPath, ec);
        if (!ec) {
            totalSize = static_cast<int64_t>(fsSize);
        }
    }

    const double durationSec = fmt->duration > 0
        ? static_cast<double>(fmt->duration) / AV_TIME_BASE
        : 0.0;

    _originalFile.size = totalSize > 0 ? totalSize : 0;

    if (videoStream >= 0) {
        AVCodecParameters* vParams = fmt->streams[videoStream]->codecpar;
        const AVCodec* vCodec = avcodec_find_decoder(vParams->codec_id);

        if (vBitRateBps <= 0 && durationSec > 0 && videoSize > 0) {
            vBitRateBps = static_cast<int64_t>((videoSize * 8.0) / durationSec);
        }
        if (videoSize <= 0 && vBitRateBps > 0 && durationSec > 0) {
            videoSize = static_cast<int64_t>((vBitRateBps / 8.0) * durationSec);
        }

        _originalFile.hasVStream = true;
        _originalFile.width = vParams->width;
        _originalFile.height = vParams->height;
        _originalFile.duration = durationSec;
        _originalFile.vSize = videoSize > 0 ? videoSize : 0;
        _originalFile.vBitRate = vBitRateBps > 0 ? (vBitRateBps / 1000) : 0;
        _originalFile.vDecoder = (vCodec) ? vCodec->name : "NA";
        _originalFile.vCodec = avcodec_get_name(vParams->codec_id);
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

        _originalFile.hasAStream = true;
        _originalFile.duration = durationSec;
        _originalFile.aSize = audioSize > 0 ? audioSize : 0;
        _originalFile.aBitRate = aBitRateBps > 0 ? (aBitRateBps / 1000) : 0;
        _originalFile.aDecoder = (aCodec) ? aCodec->name : "NA";
        _originalFile.aCodec = avcodec_get_name(aParams->codec_id);
    }

    avformat_close_input(&fmt);
    return true;
}