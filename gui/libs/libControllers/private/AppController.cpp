// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libControllers/public/AppController.h"
#include "libUtils/public/Utils.h"

#include <array>
#include <cctype>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <string>

#ifndef STREAMSMITH_VERSION
#define STREAMSMITH_VERSION "v1.0.0"
#endif

#ifndef STREAMSMITH_GITHUB_REPO
#define STREAMSMITH_GITHUB_REPO "Madusanka-Jayarathna/StreamSmith"
#endif

using json = nlohmann::json;

namespace {
std::array<int, 3> parseSemver(const std::string& tag) {
    std::array<int, 3> parts{0, 0, 0};
    size_t i = 0;
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) {
        i = 1;
    }
    for (int partIdx = 0; partIdx < 3 && i < tag.size(); ++partIdx) {
        int val = 0;
        while (i < tag.size() && std::isdigit(static_cast<unsigned char>(tag[i]))) {
            val = val * 10 + (tag[i] - '0');
            ++i;
        }
        parts[static_cast<size_t>(partIdx)] = val;
        if (i < tag.size() && tag[i] == '.') {
            ++i;
        } else {
            break;
        }
    }
    return parts;
}

bool isNewerVersion(const std::string& latestTag, const std::string& currentTag) {
    return parseSemver(latestTag) > parseSemver(currentTag);
}

std::string trimLine(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    return s.substr(start);
}

std::string extractFirstLine(const std::string& text) {
    size_t pos = text.find_first_of("\r\n");
    return trimLine(pos == std::string::npos ? text : text.substr(0, pos));
}

std::string parseFfmpegVersion(const std::string& output) {
    const std::string firstLine = extractFirstLine(output);
    const std::string prefix = "ffmpeg version ";
    size_t pos = firstLine.find(prefix);
    if (pos == std::string::npos) {
        return firstLine;
    }
    size_t start = pos + prefix.size();
    size_t end = firstLine.find_first_of(" \t", start);
    std::string ver = (end == std::string::npos) ? firstLine.substr(start) : firstLine.substr(start, end - start);
    if (ver.empty()) {
        return "";
    }
    return (ver[0] == 'v' || ver[0] == 'V') ? ver : ("v" + ver);
}
} // namespace

AppController::AppController(slint::ComponentHandle<MainWindow> window)
    : _weakWindow(window) {
    if (auto handle = _weakWindow.lock()) {
        const auto& bridge = (*handle)->global<AppBridge>();
        bridge.set_current_version(STREAMSMITH_VERSION);
        bridge.set_release_url(slint::SharedString(
            std::string("https://github.com/") + STREAMSMITH_GITHUB_REPO + "/releases"));
    }
    wireCallbacks();
    detectToolVersions();
}

AppController::~AppController() {
    joinWorker();
    if (_toolsWorker.joinable()) {
        _toolsWorker.join();
    }
}

void
AppController::detectToolVersions() {
    auto weakWin = _weakWindow;
    _toolsWorker = std::thread([weakWin]() {
        auto [ytCode, ytOut] = Utils::executeCommand("yt-dlp --version");
        std::string ytVer = extractFirstLine(ytOut);
        if (ytCode == 0 && !ytVer.empty()) {
            if (ytVer[0] != 'v' && ytVer[0] != 'V') {
                ytVer = "v" + ytVer;
            }
        } else {
            ytVer = "not found";
        }

        auto [ffCode, ffOut] = Utils::executeCommand("ffmpeg -version");
        std::string ffVer = (ffCode == 0) ? parseFfmpegVersion(ffOut) : "";
        if (ffVer.empty()) {
            ffVer = "not found";
        }

        slint::invoke_from_event_loop([weakWin, ytVer, ffVer]() {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<AppBridge>();
            bridge.set_ytdlp_version(slint::SharedString(ytVer));
            bridge.set_ffmpeg_version(slint::SharedString(ffVer));
        });
    });
}

void
AppController::joinWorker() {
    if (_worker.joinable()) {
        _worker.join();
    }
}

void
AppController::wireCallbacks() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<AppBridge>();
    bridge.on_check_update_requested([this]() { checkForUpdates(); });
    bridge.on_open_release_page_requested([this]() { openReleasePage(); });
}

void
AppController::checkForUpdates() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const auto& bridge = (*handle)->global<AppBridge>();
    if (bridge.get_update_checking()) {
        return;
    }

    joinWorker();
    bridge.set_update_checking(true);
    bridge.set_update_available(false);
    bridge.set_latest_version("");
    bridge.set_update_status("Checking GitHub releases for updates...");

    auto weakWin = _weakWindow;
    _worker = std::thread([weakWin]() {
        const std::string apiUrl =
            std::string("https://api.github.com/repos/") + STREAMSMITH_GITHUB_REPO + "/releases/latest";
        const std::string defaultReleasesUrl =
            std::string("https://github.com/") + STREAMSMITH_GITHUB_REPO + "/releases";

#if defined(_WIN32)
        const std::string curlBin = "curl.exe";
#else
        const std::string curlBin = "curl";
#endif
        const std::string command =
            curlBin + " -fsSL --max-time 10 -H " +
            Utils::quoteShellArgument("Accept: application/vnd.github+json") +
            " -H " + Utils::quoteShellArgument("User-Agent: StreamSmith-Updater") +
            " " + Utils::quoteShellArgument(apiUrl);

        auto [exitCode, body] = Utils::executeCommand(command);

        bool checkSucceeded = false;
        bool hasNewer = false;
        std::string latestTag;
        std::string htmlUrl = defaultReleasesUrl;
        std::string statusMsg;

        if (exitCode == 0 && !body.empty()) {
            try {
                json data = json::parse(body);
                if (data.contains("tag_name") && data["tag_name"].is_string()) {
                    latestTag = data["tag_name"].get<std::string>();
                    if (data.contains("html_url") && data["html_url"].is_string()) {
                        htmlUrl = data["html_url"].get<std::string>();
                    }
                    checkSucceeded = true;
                    hasNewer = isNewerVersion(latestTag, STREAMSMITH_VERSION);
                    if (hasNewer) {
                        statusMsg = "A new version (" + latestTag + ") is available!";
                    } else {
                        statusMsg = std::string("You are running the latest version (") +
                                    STREAMSMITH_VERSION + ").";
                    }
                }
            } catch (const json::exception&) {
                checkSucceeded = false;
            }
        }

        if (!checkSucceeded) {
            statusMsg = "Unable to find a newer GitHub release right now (offline or no published release yet).";
        }

        slint::invoke_from_event_loop([weakWin, hasNewer, latestTag, htmlUrl, statusMsg]() {
            auto handle = weakWin.lock();
            if (!handle) {
                return;
            }
            const auto& bridge = (*handle)->global<AppBridge>();
            bridge.set_update_checking(false);
            bridge.set_update_available(hasNewer);
            bridge.set_latest_version(slint::SharedString(latestTag));
            bridge.set_release_url(slint::SharedString(htmlUrl));
            bridge.set_update_status(slint::SharedString(statusMsg));
        });
    });
}

void
AppController::openReleasePage() {
    auto handle = _weakWindow.lock();
    if (!handle) {
        return;
    }
    const std::string url = std::string((*handle)->global<AppBridge>().get_release_url());
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
        return;
    }

#if defined(_WIN32)
    Utils::executeCommand("cmd /c start \"\" " + Utils::quoteShellArgument(url));
#elif defined(__APPLE__)
    Utils::executeCommand("open " + Utils::quoteShellArgument(url));
#else
    Utils::executeCommand("xdg-open " + Utils::quoteShellArgument(url) + " >/dev/null 2>&1 &");
#endif
}
