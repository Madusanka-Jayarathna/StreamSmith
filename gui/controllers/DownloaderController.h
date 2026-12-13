// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include "MainWindow.h"
#include "libDownloader/public/DownloaderCore.h"

#include <mutex>
#include <string>
#include <thread>
#include <vector>

class DownloaderController {
public:
    explicit DownloaderController(slint::ComponentHandle<MainWindow> window);
    ~DownloaderController();

    DownloaderController(const DownloaderController&) = delete;
    DownloaderController& operator=(const DownloaderController&) = delete;

private:
    void setupInitialDirectory();
    void wireCallbacks();
    void startAnalyze();
    void startDownload();
    void updateEstimatedSize();
    void joinWorker();

private:
    slint::ComponentWeakHandle<MainWindow> _weakWindow;
    std::mutex                             _stateMutex;
    std::thread                            _worker;
    bool                                   _usedImpersonate{false};
    std::vector<DownloaderCore::StreamInfo> _videoFormats;
    std::vector<DownloaderCore::StreamInfo> _audioFormats;
};
