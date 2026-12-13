// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include <iostream>
#include <string>

#include "libMain/public/MainApp.h"
#include "libDownloader/public/DownloaderApp.h"
#include "libConverter/public/ConverterApp.h"
#include "libUtils/public/Utils.h"

void
MainApp::run(){
    while (true) {
        showProductTitle();
        int product = selectedProduct();

        if (product == 1) {
            DownloaderApp downloader;
            downloader.run();
        } else if (product == 2) {
            ConverterApp converter;
            converter.run();
        } else if (product == 0) {
            continue;
        } else if (product == -1) {
            break;
        }
    }
}

void
MainApp::showProductTitle(){
    std::cout << "\n";
    std::cout << "--------------------------------------------------" << "\n";
    std::cout << "         Stream Downloader & Converter            " << "\n";    
    std::cout << "--------------------------------------------------" << "\n";
}

int
MainApp::selectedProduct(){
    std::cout << "              1    - Downloader\n";
    std::cout << "              2    - Converter\n";
    std::cout << "              0    - Back\n";
    std::cout << "             -1    - Exit\n\n";
    
    const std::string msg = "Select Product: ";
    int product = -1;
    while (true) {
        if (Utils::isNumeric(Utils::getUserInput(msg), product) &&
            (product == -1 || product == 0 || product == 1 || product == 2)) {
            return product;
        }
        std::cout << "ERROR     : Invalid product selected. Please re-enter\n\n";
    }
}