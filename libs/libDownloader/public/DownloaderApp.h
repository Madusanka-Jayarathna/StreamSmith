// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#pragma once

#include <cstddef>
#include <map>
#include <string>

#include "libDownloader/public/DownloaderCoreTypes.h"

class DownloaderApp{
public:
    using DownloadMode = DownloaderCoreTypes::DownloadMode;
    using StreamInfo = DownloaderCoreTypes::StreamInfo;

public:
    DownloaderApp();
    void run();

private:
    void showProductTitle();
    bool showAvailableFormats(bool isVideo, bool isAudio);
    void getURL();
    void getDownloadPath();
    bool isValidUrlSyntax(const std::string& url);
    bool analyzeURL(const std::string& url);
    void startDownload();
    bool DownloadMedia(DownloaderApp::DownloadMode mode, const int& videoId = -1, const int& audioId = -1);

private:
    bool                                    _useImpersonate;
    std::string                             _url;
    std::string                             _downloadPath; 
    std::map<size_t, StreamInfo>            _videoFormats;
    std::map<size_t, StreamInfo>            _audioFormats;
};
