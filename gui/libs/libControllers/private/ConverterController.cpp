// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libControllers/public/ConverterController.h"
#include "libPlatform/public/FileDialog.h"
#include "libConverter/public/ConverterCore.h"
#include "libUtils/public/Utils.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>

namespace {
enum StatusKind : int {
    StatusNeutral = 0,
    StatusInfo = 1,
    StatusSuccess = 2,
    StatusError = 3,
};

std::string trimCopy(std::string value) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!value.empty() && isSpace(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() && isSpace(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

std::shared_ptr<slint::VectorModel<slint::SharedString>> makeStringModel(
    const std::vector<std::string>& items) {
    std::vector<slint::SharedString> converted;
    converted.reserve(items.size());
    for (const auto& item : items) {
        converted.emplace_back(item);
    }
    return std::make_shared<slint::VectorModel<slint::SharedString>>(std::move(converted));
}

std::string formatDuration(double seconds) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f s", seconds);
    return std::string(buf);
}
} // namespace

ConverterController::ConverterController(slint::ComponentHandle<MainWindow> window)
    : _weakWindow(window) {
    populateContainers();
    wireCallbacks();
}

ConverterController::~ConverterController() {
    joinWorker();
}

void
ConverterController::joinWorker() {
    if (_worker.joinable()) {
        _worker.join();
    }
}

void
ConverterController::populateContainers() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }

    const auto& containers = ConverterCore::supportedContainers();
    std::vector<std::string> names;
    names.reserve(containers.size());
    for (const auto& c : containers) {
        names.push_back(c.name);
    }

    const auto& bridge = (*handle)->global<ConverterBridge>();
    bridge.set_container_options(makeStringModel(names));
    bridge.set_selected_container(0);
}

void
ConverterController::wireCallbacks() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }

    const auto& bridge = (*handle)->global<ConverterBridge>();
    bridge.on_browse_file_requested([this]() {
        auto handle = _weakWindow.lock();
        if (!handle) {
            return;
        }
        const auto& bridge = (*handle)->global<ConverterBridge>();
        std::string initialDir;
        const std::string currentPath = trimCopy(std::string(bridge.get_source_path()));
        if (!currentPath.empty()) {
            std::filesystem::path p(currentPath);
            if (Utils::analyzePath(p.parent_path().string())) {
                initialDir = p.parent_path().string();
            }
        }
        if (auto selected = FileDialog::selectFile(initialDir)) {
            bridge.set_source_path(slint::SharedString(*selected));
            startInspect();
        }
    });
    bridge.on_inspect_requested([this]() { startInspect(); });
    bridge.on_container_changed([this]() { refreshCodecOptions(); });
    bridge.on_options_changed([this]() { updateTargetPlanPreview(); });
    bridge.on_convert_requested([this]() { startConvert(); });
}

void
ConverterController::startInspect() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<ConverterBridge>();
    if (bridge.get_is_busy()) {
        return;
    }

    const std::string filePath = trimCopy(std::string(bridge.get_source_path()));
    if (filePath.empty() || !Utils::analyzeFile(filePath)) {
        bridge.set_status_text("Status: Please choose a valid local media file");
        bridge.set_status_kind(StatusError);
        return;
    }

    joinWorker();
    bridge.set_source_path(slint::SharedString(filePath));
    bridge.set_is_busy(true);
    bridge.set_is_indeterminate(true);
    bridge.set_progress(0.0f);
    bridge.set_status_text("Status: Inspecting media streams...");
    bridge.set_status_kind(StatusInfo);
    bridge.set_detail_log("");

    auto weakWin = _weakWindow;
    _worker = std::thread([this, weakWin, filePath]() {
        auto analysis = ConverterCore::analyzeFile(filePath);

        slint::invoke_from_event_loop([this, weakWin, analysis = std::move(analysis)]() mutable {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<ConverterBridge>();
            bridge.set_is_busy(false);
            bridge.set_is_indeterminate(false);

            if (!analysis.success) {
                bridge.set_has_analyzed(false);
                bridge.set_can_convert(false);
                bridge.set_status_text(slint::SharedString("Error: " + analysis.errorMessage));
                bridge.set_status_kind(StatusError);
                return;
            }

            {
                std::lock_guard<std::mutex> lock(_stateMutex);
                _hasAnalyzed = true;
                _mediaDir = analysis.mediaDir;
                _originalFile = analysis.info;
                _plannedTarget = ConverterCore::MediaInfo{};
            }

            const auto& info = analysis.info;
            const std::string resStr = (info.width > 0 && info.height > 0)
                ? (std::to_string(info.width) + "x" + std::to_string(info.height))
                : "N/A";
            const std::string summary =
                info.fileName + "  |  Duration: " + formatDuration(info.duration) +
                "  |  Size: " + Utils::formatBytes(info.size) +
                "  |  Resolution: " + resStr;

            std::string streamsLine;
            if (info.hasVStream) {
                streamsLine += "Video: " + info.vCodec + " (" + info.vDecoder + ") " +
                               std::to_string(info.vBitRate) + " kbps, " + Utils::formatBytes(info.vSize);
            }
            if (info.hasAStream) {
                if (!streamsLine.empty()) {
                    streamsLine += "   |   ";
                }
                streamsLine += "Audio: " + info.aCodec + " (" + info.aDecoder + ") " +
                               std::to_string(info.aBitRate) + " kbps, " + Utils::formatBytes(info.aSize);
            }

            bridge.set_has_analyzed(true);
            bridge.set_has_source_video(info.hasVStream);
            bridge.set_has_source_audio(info.hasAStream);
            bridge.set_source_summary(slint::SharedString(summary));
            bridge.set_source_streams(slint::SharedString(streamsLine));

            if (info.hasVStream) {
                const int64_t defW = (info.width >= 2 && info.width <= 5000) ? (info.width & ~1LL) : 1280;
                const int64_t defH = (info.height >= 2 && info.height <= 5000) ? (info.height & ~1LL) : 720;
                bridge.set_target_width(slint::SharedString(std::to_string(defW)));
                bridge.set_target_height(slint::SharedString(std::to_string(defH)));
            } else {
                bridge.set_target_width("");
                bridge.set_target_height("");
            }

            // Pick a matching default container when source is audio-only
            if (!info.hasVStream && info.hasAStream) {
                bridge.set_selected_container(2); // MP3
            } else {
                bridge.set_selected_container(1); // MP4
            }

            refreshCodecOptions();
            bridge.set_status_text("Status: Media file inspected successfully");
            bridge.set_status_kind(StatusSuccess);
        });
    });
}

void
ConverterController::refreshCodecOptions() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<ConverterBridge>();
    const auto& containers = ConverterCore::supportedContainers();
    const int containerIdx = bridge.get_selected_container();
    if (containerIdx < 0 || static_cast<size_t>(containerIdx) >= containers.size()) {
        return;
    }
    const auto& container = containers[static_cast<size_t>(containerIdx)];

    bool hasTargetVideo = false;
    {
        std::lock_guard<std::mutex> lock(_stateMutex);
        if (!_hasAnalyzed) {
            return;
        }
        hasTargetVideo = _originalFile.hasVStream && !container.videoCodecs.empty();
        _currentVideoCodecs = hasTargetVideo
            ? container.videoCodecs
            : std::vector<std::string>{"Not applicable"};
        _currentAudioCodecs = _originalFile.hasAStream
            ? container.audioCodecs
            : std::vector<std::string>{"No audio in source"};
    }

    bridge.set_has_target_video(hasTargetVideo);
    bridge.set_video_codec_options(makeStringModel(_currentVideoCodecs));
    bridge.set_selected_video_codec(0);

    bridge.set_audio_codec_options(makeStringModel(_currentAudioCodecs));
    int defaultAudioIdx = 0;
    if (_currentAudioCodecs.size() > 1 && _currentAudioCodecs[0] == "No audio") {
        defaultAudioIdx = 1;
    }
    bridge.set_selected_audio_codec(defaultAudioIdx);

    updateTargetPlanPreview();
}

void
ConverterController::updateTargetPlanPreview() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<ConverterBridge>();

    ConverterCore::PlanRequest req;
    {
        std::lock_guard<std::mutex> lock(_stateMutex);
        if (!_hasAnalyzed) {
            bridge.set_can_convert(false);
            bridge.set_has_target_audio(false);
            bridge.set_target_summary("");
            return;
        }

        const auto& containers = ConverterCore::supportedContainers();
        const int cIdx = bridge.get_selected_container();
        if (cIdx < 0 || static_cast<size_t>(cIdx) >= containers.size()) {
            bridge.set_can_convert(false);
            return;
        }

        req.mediaDir = _mediaDir;
        req.original = _originalFile;
        req.containerName = containers[static_cast<size_t>(cIdx)].name;
        req.videoCompression = bridge.get_video_compression();
        req.audioCompression = bridge.get_audio_compression();

        const int vIdx = bridge.get_selected_video_codec();
        if (bridge.get_has_target_video() && vIdx >= 0 &&
            static_cast<size_t>(vIdx) < _currentVideoCodecs.size()) {
            req.videoCodec = _currentVideoCodecs[static_cast<size_t>(vIdx)];
        }

        const int aIdx = bridge.get_selected_audio_codec();
        if (_originalFile.hasAStream && aIdx >= 0 &&
            static_cast<size_t>(aIdx) < _currentAudioCodecs.size()) {
            req.audioCodec = _currentAudioCodecs[static_cast<size_t>(aIdx)];
        } else {
            req.audioCodec = "No audio";
        }

        if (!req.videoCodec.empty()) {
            int w = 0;
            int h = 0;
            const std::string wStr = trimCopy(std::string(bridge.get_target_width()));
            const std::string hStr = trimCopy(std::string(bridge.get_target_height()));
            if (!Utils::isNumeric(wStr, w) || !Utils::isNumeric(hStr, h)) {
                bridge.set_can_convert(false);
                bridge.set_has_target_audio(req.audioCodec != "No audio" && _originalFile.hasAStream);
                bridge.set_target_summary("Enter valid even numeric Width and Height (2-5000).");
                return;
            }
            req.width = w;
            req.height = h;
        }
    }

    bridge.set_has_target_audio(req.audioCodec != "No audio" && req.original.hasAStream);

    const auto plan = ConverterCore::buildTargetPlan(req);
    if (!plan.success) {
        bridge.set_can_convert(false);
        bridge.set_target_summary(slint::SharedString(plan.errorMessage));
        return;
    }

    {
        std::lock_guard<std::mutex> lock(_stateMutex);
        _plannedTarget = plan.target;
    }

    std::string preview = "Output: " + plan.target.fileName +
                          "  |  Est. Size: " + Utils::formatBytes(plan.target.size);
    if (plan.target.hasVStream) {
        preview += "  |  Video: " + plan.target.vCodec + " (" +
                   std::to_string(plan.target.width) + "x" + std::to_string(plan.target.height) +
                   (plan.target.vDecoder == "mpeg2video" ? ", q=" : ", CRF=") +
                   std::to_string(plan.target.crf) + ")";
    }
    if (plan.target.hasAStream) {
        preview += "  |  Audio: " + plan.target.aCodec + " (" +
                   std::to_string(plan.target.aBitRate) + " kbps)";
    }

    bridge.set_can_convert(true);
    bridge.set_target_summary(slint::SharedString(preview));
}

void
ConverterController::startConvert() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<ConverterBridge>();
    if (bridge.get_is_busy()) {
        return;
    }

    updateTargetPlanPreview();
    if (!bridge.get_can_convert()) {
        bridge.set_status_text("Status: Fix target settings before converting");
        bridge.set_status_kind(StatusError);
        return;
    }

    std::string mediaDir;
    std::string inputFileName;
    ConverterCore::MediaInfo targetCopy;
    double durationSec = 0.0;
    {
        std::lock_guard<std::mutex> lock(_stateMutex);
        if (!_hasAnalyzed) {
            return;
        }
        mediaDir = _mediaDir;
        inputFileName = _originalFile.fileName;
        targetCopy = _plannedTarget;
        durationSec = _originalFile.duration;
    }

    joinWorker();
    bridge.set_is_busy(true);
    bridge.set_is_indeterminate(durationSec <= 0.0);
    bridge.set_progress(0.0f);
    bridge.set_status_text("Status: Converting with FFmpeg...");
    bridge.set_status_kind(StatusInfo);
    bridge.set_detail_log("");

    auto weakWin = _weakWindow;
    _worker = std::thread([this, weakWin, mediaDir, targetCopy = std::move(targetCopy), inputFileName, durationSec]() {
        auto result = ConverterCore::convert(
            mediaDir,
            targetCopy,
            inputFileName,
            [weakWin, durationSec](const std::string& line) {
                double elapsedSec = 0.0;
                const bool hasTime =
                    (durationSec > 0.0) && ConverterCore::parseProgressSeconds(line, elapsedSec);

                slint::invoke_from_event_loop([weakWin, line, hasTime, elapsedSec, durationSec]() {
                    auto handle = weakWin.lock();
                    if (!handle) {
                        return;
                    }
                    const auto& bridge = (*handle)->global<ConverterBridge>();
                    if (!line.empty()) {
                        bridge.set_detail_log(slint::SharedString(line));
                    }
                    if (hasTime) {
                        const float pct = static_cast<float>(
                            std::clamp(elapsedSec / durationSec, 0.0, 1.0));
                        bridge.set_is_indeterminate(false);
                        bridge.set_progress(pct);
                        bridge.set_status_text(slint::SharedString(
                            "Status: Converting... " + std::to_string(static_cast<int>(pct * 100.0f)) + "%"));
                        bridge.set_status_kind(StatusInfo);
                    }
                });
            },
            true);

        slint::invoke_from_event_loop([this, weakWin, result = std::move(result)]() {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<ConverterBridge>();
            bridge.set_is_busy(false);
            bridge.set_is_indeterminate(false);

            if (result.success) {
                bridge.set_progress(1.0f);
                bridge.set_status_text(slint::SharedString("Status: Complete! Saved to " + result.outputPath));
                bridge.set_status_kind(StatusSuccess);
                // Refresh output preview so a repeat run picks the next non-colliding filename
                updateTargetPlanPreview();
            } else {
                bridge.set_progress(0.0f);
                bridge.set_status_text(slint::SharedString("Conversion Error: " + result.errorMessage));
                bridge.set_status_kind(StatusError);
            }
        });
    });
}
