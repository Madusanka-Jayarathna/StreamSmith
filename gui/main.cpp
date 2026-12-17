// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "MainWindow.h"
#include "libControllers/public/AppController.h"
#include "libControllers/public/ConverterController.h"
#include "libControllers/public/DownloaderController.h"
#include "libPlatform/public/AppIcon.h"
#include "libUtils/public/Utils.h"

int
main(int argc, char* argv[]) {
    Utils::setupBundledPath(argc > 0 ? argv[0] : nullptr);
    auto main_window = MainWindow::create();
    AppIcon::applyPlatformAppIcon();
    AppController app_controller(main_window);
    DownloaderController downloader_controller(main_window);
    ConverterController converter_controller(main_window);
    main_window->run();
    return 0;
}
