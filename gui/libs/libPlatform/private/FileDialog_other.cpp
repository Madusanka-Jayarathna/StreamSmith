// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include "libPlatform/public/FileDialog.h"
#include "libUtils/public/Utils.h"

#if defined(_WIN32)
#include <shobjidl.h>
#include <windows.h>
#endif

#if defined(_WIN32)
namespace {
std::optional<std::string>
runWinOpenDialog(bool pickFolders) {
    std::optional<std::string> result;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool didInit = SUCCEEDED(hr);
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        if (SUCCEEDED(dialog->GetOptions(&options))) {
            if (pickFolders) {
                dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
            } else {
                dialog->SetOptions(options | FOS_FILEMUSTEXIST);
            }
        }
        if (SUCCEEDED(dialog->Show(nullptr))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    int len = WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr);
                    if (len > 1) {
                        std::string utf8(static_cast<size_t>(len - 1), '\0');
                        WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8.data(), len, nullptr, nullptr);
                        result = utf8;
                    }
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (didInit) {
        CoUninitialize();
    }
    return result;
}
} // namespace
#endif

std::optional<std::string>
FileDialog::selectDirectory(const std::string& initialDir) {
#if defined(_WIN32)
    (void)initialDir;
    return runWinOpenDialog(true);
#else
    std::string cmd;
    if (Utils::executeCommand("command -v zenity >/dev/null 2>&1").first == 0) {
        cmd = "zenity --file-selection --directory";
        if (!initialDir.empty()) {
            cmd += " --filename=" + Utils::quoteShellArgument(initialDir + "/");
        }
    } else if (Utils::executeCommand("command -v kdialog >/dev/null 2>&1").first == 0) {
        cmd = "kdialog --getexistingdirectory " + Utils::quoteShellArgument(initialDir.empty() ? "." : initialDir);
    } else {
        return std::nullopt;
    }

    auto [code, out] = Utils::executeCommand(cmd);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    if (code == 0 && !out.empty()) {
        return out;
    }
    return std::nullopt;
#endif
}

std::optional<std::string>
FileDialog::selectFile(const std::string& initialDir) {
#if defined(_WIN32)
    (void)initialDir;
    return runWinOpenDialog(false);
#else
    std::string cmd;
    if (Utils::executeCommand("command -v zenity >/dev/null 2>&1").first == 0) {
        cmd = "zenity --file-selection";
        if (!initialDir.empty()) {
            cmd += " --filename=" + Utils::quoteShellArgument(initialDir + "/");
        }
    } else if (Utils::executeCommand("command -v kdialog >/dev/null 2>&1").first == 0) {
        cmd = "kdialog --getopenfilename " + Utils::quoteShellArgument(initialDir.empty() ? "." : initialDir);
    } else {
        return std::nullopt;
    }

    auto [code, out] = Utils::executeCommand(cmd);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    if (code == 0 && !out.empty()) {
        return out;
    }
    return std::nullopt;
#endif
}
