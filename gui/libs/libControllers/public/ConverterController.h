// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include "MainWindow.h"
#include "libConverter/public/ConverterCoreTypes.h"

#include <mutex>
#include <string>
#include <thread>
#include <vector>

class ConverterController {
public:
    explicit ConverterController(slint::ComponentHandle<MainWindow> window);
    ~ConverterController();

    ConverterController(const ConverterController&) = delete;
    ConverterController& operator=(const ConverterController&) = delete;

private:
    void wireCallbacks();
    void populateContainers();
    void startInspect();
    void refreshCodecOptions();
    void updateTargetPlanPreview();
    void startConvert();
    void joinWorker();

private:
    slint::ComponentWeakHandle<MainWindow> _weakWindow;
    std::mutex                             _stateMutex;
    std::thread                            _worker;
    bool                                   _hasAnalyzed{false};
    std::string                            _mediaDir;
    ConverterCoreTypes::MediaInfo          _originalFile;
    ConverterCoreTypes::MediaInfo          _plannedTarget;
    std::vector<std::string>               _currentVideoCodecs;
    std::vector<std::string>               _currentAudioCodecs;
};
