// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libControllers/public/DownloaderController.h"
#include "libPlatform/public/FileDialog.h"
#include "libDownloader/public/DownloaderCore.h"
#include "libUtils/public/Utils.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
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
} // namespace

DownloaderController::DownloaderController(slint::ComponentHandle<MainWindow> window)
    : _weakWindow(window) {
    setupInitialDirectory();
    wireCallbacks();
}

DownloaderController::~DownloaderController() {
    joinWorker();
}

void
DownloaderController::joinWorker() {
    if (_worker.joinable()) {
        _worker.join();
    }
}

void
DownloaderController::setupInitialDirectory() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }

    std::string defaultDir;
    const char* home = std::getenv("HOME");
#if defined(_WIN32)
    if (!home) {
        home = std::getenv("USERPROFILE");
    }
#endif
    if (home) {
        std::filesystem::path downloads = std::filesystem::path(home) / "Downloads";
        if (Utils::analyzePath(downloads.string())) {
            defaultDir = downloads.string();
        }
    }
    if (defaultDir.empty()) {
        defaultDir = std::filesystem::current_path().string();
    }

    (*handle)->global<DownloaderBridge>().set_download_dir(slint::SharedString(defaultDir));
}

void
DownloaderController::wireCallbacks() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }

    const auto& bridge = (*handle)->global<DownloaderBridge>();
    bridge.on_analyze_requested([this]() { startAnalyze(); });
    bridge.on_browse_dir_requested([this]() {
        auto handle = _weakWindow.lock();
        if (!handle) {
            return;
        }
        const auto& bridge = (*handle)->global<DownloaderBridge>();
        std::string current = std::string(bridge.get_download_dir());
        if (auto selected = FileDialog::selectDirectory(current)) {
            bridge.set_download_dir(slint::SharedString(*selected));
        }
    });
    bridge.on_selection_changed([this]() { updateEstimatedSize(); });
    bridge.on_download_requested([this]() { startDownload(); });
}

void
DownloaderController::updateEstimatedSize() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<DownloaderBridge>();

    std::lock_guard<std::mutex> lock(_stateMutex);
    if (_videoFormats.empty() && _audioFormats.empty()) {
        bridge.set_estimated_size("--");
        return;
    }

    const int mode = bridge.get_selected_mode();
    const int vIdx = bridge.get_selected_video();
    const int aIdx = bridge.get_selected_audio();

    int64_t vSize = 0;
    if (vIdx >= 0 && static_cast<size_t>(vIdx) < _videoFormats.size()) {
        vSize = std::max<int64_t>(0, _videoFormats[static_cast<size_t>(vIdx)].sizeBytes);
    }

    int64_t aSize = 0;
    if (aIdx >= 0 && static_cast<size_t>(aIdx) < _audioFormats.size()) {
        aSize = std::max<int64_t>(0, _audioFormats[static_cast<size_t>(aIdx)].sizeBytes);
    }

    int64_t totalBytes = 0;
    if (mode == 0) {
        int64_t maxV = 0;
        for (const auto& v : _videoFormats) {
            maxV = std::max(maxV, v.sizeBytes);
        }
        int64_t maxA = 0;
        for (const auto& a : _audioFormats) {
            maxA = std::max(maxA, a.sizeBytes);
        }
        totalBytes = maxV + maxA;
    } else if (mode == 1) {
        totalBytes = vSize;
    } else if (mode == 2) {
        totalBytes = aSize;
    } else {
        totalBytes = vSize + aSize;
    }

    if (totalBytes > 0) {
        bridge.set_estimated_size(slint::SharedString(Utils::formatBytes(totalBytes)));
    } else {
        bridge.set_estimated_size("Unknown / Variable");
    }
}

void
DownloaderController::startAnalyze() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<DownloaderBridge>();
    if (bridge.get_is_busy()) {
        return;
    }

    const std::string url = trimCopy(std::string(bridge.get_url()));
    if (!DownloaderCore::isValidUrlSyntax(url)) {
        bridge.set_status_text("Status: Please enter a valid http:// or https:// URL");
        bridge.set_status_kind(StatusError);
        return;
    }

    joinWorker();
    bridge.set_url(slint::SharedString(url));
    bridge.set_is_busy(true);
    bridge.set_is_indeterminate(true);
    bridge.set_progress(0.0f);
    bridge.set_status_text("Status: Extracting streams & formats...");
    bridge.set_status_kind(StatusInfo);
    bridge.set_detail_log("");

    auto weakWin = _weakWindow;
    _worker = std::thread([this, weakWin, url]() {
        auto analysis = DownloaderCore::analyzeUrl(url);

        slint::invoke_from_event_loop([this, weakWin, analysis = std::move(analysis)]() mutable {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<DownloaderBridge>();
            bridge.set_is_busy(false);
            bridge.set_is_indeterminate(false);

            if (!analysis.success) {
                bridge.set_status_text(slint::SharedString("Error: " + analysis.errorMessage));
                bridge.set_status_kind(StatusError);
                return;
            }

            std::vector<std::string> vLabels;
            vLabels.reserve(analysis.videoFormats.size());
            for (const auto& v : analysis.videoFormats) {
                vLabels.push_back(v.formatLabel(true));
            }
            const bool hasVideo = !vLabels.empty();
            if (!hasVideo) {
                vLabels.push_back("No video formats found");
            }

            std::vector<std::string> aLabels;
            aLabels.reserve(analysis.audioFormats.size());
            for (const auto& a : analysis.audioFormats) {
                aLabels.push_back(a.formatLabel(false));
            }
            const bool hasAudio = !aLabels.empty();
            if (!hasAudio) {
                aLabels.push_back("No audio formats found");
            }

            {
                std::lock_guard<std::mutex> lock(_stateMutex);
                _usedImpersonate = analysis.usedImpersonate;
                _videoFormats = std::move(analysis.videoFormats);
                _audioFormats = std::move(analysis.audioFormats);
            }

            bridge.set_video_options(makeStringModel(vLabels));
            bridge.set_selected_video(0);
            bridge.set_audio_options(makeStringModel(aLabels));
            bridge.set_selected_audio(0);
            bridge.set_has_video_formats(hasVideo);
            bridge.set_has_audio_formats(hasAudio);
            bridge.set_has_analyzed(true);
            bridge.set_media_title(slint::SharedString(analysis.title));
            bridge.set_status_text("Status: Media analyzed successfully");
            bridge.set_status_kind(StatusSuccess);

            updateEstimatedSize();
        });
    });
}

void
DownloaderController::startDownload() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<DownloaderBridge>();
    if (bridge.get_is_busy()) {
        return;
    }

    const std::string url = trimCopy(std::string(bridge.get_url()));
    const std::string dir = trimCopy(std::string(bridge.get_download_dir()));
    if (!DownloaderCore::isValidUrlSyntax(url)) {
        bridge.set_status_text("Status: Please enter a valid http:// or https:// URL");
        bridge.set_status_kind(StatusError);
        return;
    }
    if (!Utils::analyzePath(dir)) {
        bridge.set_status_text("Status: Please select an existing download directory");
        bridge.set_status_kind(StatusError);
        return;
    }

    const int modeIdx = bridge.get_selected_mode();
    DownloaderCore::DownloadRequest req;
    req.url = url;
    req.downloadDir = dir;

    {
        std::lock_guard<std::mutex> lock(_stateMutex);
        req.useImpersonate = _usedImpersonate;

        switch (modeIdx) {
            case 0:
                req.mode = DownloaderCore::DownloadMode::HighestQuality;
                break;
            case 1: {
                req.mode = DownloaderCore::DownloadMode::VideoOnly;
                const int vIdx = bridge.get_selected_video();
                if (_videoFormats.empty() || vIdx < 0 || static_cast<size_t>(vIdx) >= _videoFormats.size()) {
                    bridge.set_status_text("Status: Analyze URL and select a valid video stream first");
                    bridge.set_status_kind(StatusError);
                    return;
                }
                req.videoFormatId = _videoFormats[static_cast<size_t>(vIdx)].formatID;
                break;
            }
            case 2: {
                req.mode = DownloaderCore::DownloadMode::AudioOnly;
                const int aIdx = bridge.get_selected_audio();
                if (_audioFormats.empty() || aIdx < 0 || static_cast<size_t>(aIdx) >= _audioFormats.size()) {
                    bridge.set_status_text("Status: Analyze URL and select a valid audio stream first");
                    bridge.set_status_kind(StatusError);
                    return;
                }
                req.audioFormatId = _audioFormats[static_cast<size_t>(aIdx)].formatID;
                break;
            }
            default: {
                req.mode = DownloaderCore::DownloadMode::CustomCombine;
                const int vIdx = bridge.get_selected_video();
                const int aIdx = bridge.get_selected_audio();
                if (_videoFormats.empty() || _audioFormats.empty() ||
                    vIdx < 0 || static_cast<size_t>(vIdx) >= _videoFormats.size() ||
                    aIdx < 0 || static_cast<size_t>(aIdx) >= _audioFormats.size()) {
                    bridge.set_status_text("Status: Analyze URL and select both video and audio streams");
                    bridge.set_status_kind(StatusError);
                    return;
                }
                req.videoFormatId = _videoFormats[static_cast<size_t>(vIdx)].formatID;
                req.audioFormatId = _audioFormats[static_cast<size_t>(aIdx)].formatID;
                break;
            }
        }
    }

    joinWorker();
    bridge.set_is_busy(true);
    bridge.set_is_indeterminate(true);
    bridge.set_progress(0.0f);
    bridge.set_status_text("Status: Starting download...");
    bridge.set_status_kind(StatusInfo);
    bridge.set_detail_log("");

    auto weakWin = _weakWindow;
    _worker = std::thread([weakWin, req = std::move(req)]() {
        auto result = DownloaderCore::download(
            req,
            [weakWin](const std::string& line) {
                float pct = 0.0f;
                const bool hasPct = DownloaderCore::parseProgressPercent(line, pct);
                const bool isPostProcess =
                    (line.find("[Merger]") != std::string::npos) ||
                    (line.find("[ExtractAudio]") != std::string::npos) ||
                    (line.find("[ffmpeg]") != std::string::npos);

                slint::invoke_from_event_loop([weakWin, line, pct, hasPct, isPostProcess]() {
                    auto handle = weakWin.lock();
                    if (!handle) {
                        return;
                    }
                    const auto& bridge = (*handle)->global<DownloaderBridge>();
                    if (!line.empty()) {
                        bridge.set_detail_log(slint::SharedString(line));
                    }
                    if (hasPct) {
                        bridge.set_is_indeterminate(false);
                        bridge.set_progress(pct);
                        const int displayPct = static_cast<int>(pct * 100.0f);
                        bridge.set_status_text(slint::SharedString(
                            "Status: Downloading... " + std::to_string(displayPct) + "%"));
                        bridge.set_status_kind(StatusInfo);
                    } else if (isPostProcess) {
                        bridge.set_is_indeterminate(true);
                        bridge.set_status_text("Status: Merging / converting with FFmpeg...");
                        bridge.set_status_kind(StatusInfo);
                    }
                });
            },
            true);

        slint::invoke_from_event_loop([weakWin, result = std::move(result)]() {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<DownloaderBridge>();
            bridge.set_is_busy(false);
            bridge.set_is_indeterminate(false);
            if (result.success) {
                bridge.set_progress(1.0f);
                bridge.set_status_text("Status: Download Complete!");
                bridge.set_status_kind(StatusSuccess);
            } else {
                bridge.set_progress(0.0f);
                bridge.set_status_text(slint::SharedString("Download Error: " + result.errorMessage));
                bridge.set_status_kind(StatusError);
            }
        });
    });
}
