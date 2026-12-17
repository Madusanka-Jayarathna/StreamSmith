// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include <cstddef>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>

#include "libDownloader/public/DownloaderApp.h"
#include "libDownloader/public/DownloaderCore.h"
#include "libUtils/public/Utils.h"

DownloaderApp::DownloaderApp( void ) :
    _useImpersonate(false),
    _url(""),
    _downloadPath("")
{
    _videoFormats.clear();
    _audioFormats.clear(); 
}

void
DownloaderApp::run() {
    showProductTitle();
    getDownloadPath();
    getURL();
    startDownload();
}

void
DownloaderApp::getDownloadPath() {
    const std::string msg = "Enter Download Path (default: pwd): ";
    bool success = false;
    std::string inStr;
    while(!success) {
        inStr = Utils::getUserInput(msg, true);
        if(inStr.empty()) {
            inStr = std::filesystem::current_path().string();
        }

        success = Utils::analyzePath(inStr);
        if(!success) {
            std::cout << "ERROR     : Invalid Download Path: " << inStr << std::endl << std::endl;
        } else {
            std::cout << "STATUS    : Download Directory Selected: " << inStr << std::endl << std::endl;
        } 
    }
    _downloadPath = inStr;
}

void
DownloaderApp::showProductTitle(){
    std::cout << "\n";
    std::cout << "--------------------------------------------------" << "\n";
    std::cout << "                  Downloader                      " << "\n";    
    std::cout << "--------------------------------------------------" << "\n\n";
}

bool
DownloaderApp::showAvailableFormats(bool isVideo, bool isAudio){
    bool success = false;
    if (isVideo && !_videoFormats.empty()) {
        std::cout << "\n=== Video Formats Found (" << _videoFormats.size() << ") ===\n";
        for(const auto& v: _videoFormats) {
            std::cout   << "ID: " << v.first
                        << "\t| Res: " << v.second.resolutionOrBitRate
                        << "\t| Ext: " << v.second.extension
                        << "\t| BitRate: " << v.second.bitRate << "kbps"
                        << "\t| Size: " << v.second.getSize() << "\n";
        }
        success = true;
    }

    if (isAudio && !_audioFormats.empty()) {
        std::cout << "\n=== Audio Formats Found (" << _audioFormats.size() << ") ===\n";
        for (const auto& a : _audioFormats) {
            std::cout << "ID: " << a.first 
                      << "\t| Ext: " << a.second.extension 
                      << "\t| Bitrate: " << a.second.resolutionOrBitRate 
                      << "\t| Size: " << a.second.getSize() << "\n";
        }
        success = true;
    }

    return success;
}

void
DownloaderApp::getURL() {
    const std::string msg = "Enter URL: ";
    bool success = false;
    std::string inStr;
    while(!success) {
        inStr = Utils::getUserInput(msg);
        success = analyzeURL(inStr);
    }
    _url = inStr;
}

bool 
DownloaderApp::isValidUrlSyntax(const std::string& url) {
    return DownloaderCore::isValidUrlSyntax(url);
}

bool
DownloaderApp::analyzeURL(const std::string& url) {
    _videoFormats.clear();
    _audioFormats.clear();
    _useImpersonate = false;

    const auto analysis = DownloaderCore::analyzeUrl(url);
    if (!analysis.success) {
        std::cout << "ERROR     : " << analysis.errorMessage << "\n\n";
        return false;
    }

    _useImpersonate = analysis.usedImpersonate;
    for (const auto& v : analysis.videoFormats) {
        _videoFormats.emplace(v.id, v);
    }
    for (const auto& a : analysis.audioFormats) {
        _audioFormats.emplace(a.id, a);
    }

    std::cout << "STATUS    : Successfully Extracted Media Information: " << analysis.title << std::endl << std::endl;
    return true;
}

bool 
DownloaderApp::DownloadMedia(DownloaderApp::DownloadMode mode, const int& videoId, const int& audioId) {
    DownloaderCore::DownloadRequest request;
    request.url = _url;
    request.downloadDir = _downloadPath;
    request.mode = mode;
    request.useImpersonate = _useImpersonate;

    if (mode == DownloadMode::VideoOnly || mode == DownloadMode::CustomCombine) {
        if (videoId < 0) {
            std::cout << "ERROR     : Video ID is required.\n";
            return false;
        }
        auto it = _videoFormats.find(static_cast<size_t>(videoId));
        if (it == _videoFormats.end()) {
            std::cout << "ERROR     : Valid Video ID is required.\n";
            return false;
        }
        request.videoFormatId = it->second.formatID;
    }

    if (mode == DownloadMode::AudioOnly || mode == DownloadMode::CustomCombine) {
        if (audioId < 0) {
            std::cout << "ERROR     : Audio ID is required.\n";
            return false;
        }
        auto it = _audioFormats.find(static_cast<size_t>(audioId));
        if (it == _audioFormats.end()) {
            std::cout << "ERROR     : Valid Audio ID is required.\n";
            return false;
        }
        request.audioFormatId = it->second.formatID;
    }

    const auto result = DownloaderCore::download(
        request,
        [](const std::string& line) {
            std::cout << line << '\n' << std::flush;
        },
        false);

    if (result.success) {
        std::cout << "\nSTATUS    : Download Complete!\n";
    } else {
        std::cout << "\nERROR     : Download Failed! (" << result.errorMessage << ")\n";
    }
    return result.success;
}

void
DownloaderApp::startDownload() {
    const auto selectStreamId = [](const std::string& prompt, const std::map<size_t, StreamInfo>& formats) {
        int id = -1;
        while (true) {
            if (Utils::isNumeric(Utils::getUserInput(prompt), id) &&
                id >= 0 &&
                formats.find(static_cast<size_t>(id)) != formats.end()) {
                return id;
            }
            std::cout << "ERROR     : Invalid stream ID. Please re-enter\n";
        }
    };

    while (true) {
        std::cout << "\n";
        std::cout << "1 - Highest Quality Available\n";
        std::cout << "2 - Video Only\n";
        std::cout << "3 - Audio Only\n";
        std::cout << "4 - Custom\n";
        std::cout << "0 - Back\n";
        
        const std::string msg = "Select Download Mode: ";
        int mode = 0;
        while (true) {
            if (Utils::isNumeric(Utils::getUserInput(msg), mode) && mode >= 0 && mode <= 4) {
                break;
            }
            std::cout << "ERROR     : Invalid Download Mode Selected. Please re-enter\n";
        }

        if (mode == 0) {
            return;
        }

        const std::string vMsg = "Select Required Video (ID): ";
        const std::string aMsg = "Select Required Audio (ID): ";

        if (mode == 1) {
            std::cout << "Downloading Highest Quality Media\n";
            DownloadMedia(DownloaderApp::DownloadMode::HighestQuality);
            return;
        } else if (mode == 2) {
            if (_videoFormats.empty()) {
                std::cout << "ERROR     : No video formats available for this URL.\n";
                continue;
            }
            showAvailableFormats(true, false);
            int vID = selectStreamId(vMsg, _videoFormats);
            DownloadMedia(DownloaderApp::DownloadMode::VideoOnly, vID);
            return;
        } else if (mode == 3) {
            if (_audioFormats.empty()) {
                std::cout << "ERROR     : No audio formats available for this URL.\n";
                continue;
            }
            showAvailableFormats(false, true);
            int aID = selectStreamId(aMsg, _audioFormats);
            DownloadMedia(DownloaderApp::DownloadMode::AudioOnly, -1, aID);
            return;
        } else {
            if (_videoFormats.empty() || _audioFormats.empty()) {
                std::cout << "ERROR     : Both video and audio formats are required for Custom mode.\n";
                continue;
            }
            showAvailableFormats(true, true);
            int vID = selectStreamId(vMsg, _videoFormats);
            int aID = selectStreamId(aMsg, _audioFormats);
            DownloadMedia(DownloaderApp::DownloadMode::CustomCombine, vID, aID);
            return;
        }
    }
}
