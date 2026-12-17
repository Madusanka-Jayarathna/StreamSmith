// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include "MainWindow.h"

#include <thread>

class AppController {
public:
    explicit AppController(slint::ComponentHandle<MainWindow> window);
    ~AppController();

    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

private:
    void wireCallbacks();
    void detectToolVersions();
    void checkForUpdates();
    void openReleasePage();
    void joinWorker();

private:
    slint::ComponentWeakHandle<MainWindow> _weakWindow;
    std::thread                            _worker;
    std::thread                            _toolsWorker;
};
