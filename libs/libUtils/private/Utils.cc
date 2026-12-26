// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <filesystem>

#if defined(_WIN32)
    #include <windows.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
    #include <sys/wait.h>
    #include <unistd.h>
    #include <climits>
#elif defined(__linux__)
    #include <sys/wait.h>
    #include <unistd.h>
    #include <climits>
#else
    #include <sys/wait.h>
    #include <unistd.h>
#endif

#include "libUtils/public/Utils.h"

#if defined(_WIN32)
namespace {
std::wstring utf8ToWide(const std::string& str) {
    if (str.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), wide.data(), needed);
    return wide;
}
} // namespace
#else
    #define POPEN popen
    #define PCLOSE pclose
#endif

void
Utils::setupBundledPath(const char* argv0) {
    namespace fs = std::filesystem;
    fs::path exeDir;

#if defined(_WIN32)
    char buffer[MAX_PATH];
    DWORD length = GetModuleFileNameA(NULL, buffer, MAX_PATH);
    if (length > 0) {
        exeDir = fs::path(std::string(buffer, length)).parent_path();
    }
#elif defined(__APPLE__)
    char buffer[PATH_MAX];
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) == 0) {
        std::error_code ec;
        exeDir = fs::canonical(fs::path(buffer), ec).parent_path();
    }
#elif defined(__linux__)
    char buffer[PATH_MAX];
    ssize_t count = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (count > 0) {
        buffer[count] = '\0';
        std::error_code ec;
        exeDir = fs::canonical(fs::path(buffer), ec).parent_path();
    }
#endif

    // Fallback using argv0 if platform detection did not resolve
    if (exeDir.empty() && argv0 && argv0[0] != '\0') {
        std::error_code ec;
        exeDir = fs::absolute(fs::path(argv0), ec).parent_path();
    }

    if (exeDir.empty()) {
        return;
    }

#if defined(_WIN32)
    std::string currentPath = std::getenv("PATH") ? std::getenv("PATH") : "";
    std::string newPath = exeDir.string() + ";" + currentPath;
    _putenv_s("PATH", newPath.c_str());
#else
    const char* currentPath = std::getenv("PATH");
    std::string newPath = exeDir.string() + ":" + (currentPath ? currentPath : "");
    setenv("PATH", newPath.c_str(), 1);
#endif
}

const std::string
Utils::getUserInput(const std::string& msg, bool hasDefault){
    std::string rawInput;
    bool success = false;
    
    while(!success) {
        std::cout << msg << std::flush;
        if (!std::getline(std::cin, rawInput)) {
            throw InputEofException();
        }
        // Strip trailing CR if stdin uses CRLF
        if (!rawInput.empty() && rawInput.back() == '\r') {
            rawInput.pop_back();
        }
        if(!rawInput.empty()){
            success = true;
        } else if (hasDefault) {
            success = true;
        }
    }
    return rawInput;
}

std::string
Utils::quoteShellArgument(const std::string& argument) {
#if defined(_WIN32)
    std::string quoted = "\"";
    for (char character : argument) {
        if (character == '"') {
            quoted += "\\\"";
        } else {
            quoted += character;
        }
    }
    quoted += "\"";
    return quoted;
#else
    std::string quoted = "'";
    for (char character : argument) {
        if (character == '\'') {
            quoted += "'\\''";
        } else {
            quoted += character;
        }
    }
    quoted += "'";
    return quoted;
#endif
}

std::string
Utils::formatBytes(int64_t bytes) {
    if (bytes <= 0) {
        return "unknown size";
    }
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double size = static_cast<double>(bytes);
    int i = 0;
    while (size >= 1024.0 && i < 4) {
        size /= 1024.0;
        i++;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f %s", size, units[i]);
    return std::string(buffer);
}

bool
Utils::isNumeric(const std::string& inStr, int& val) {
    if (inStr.empty()) {
        return false;
    }

    try {
        size_t charsProcessed = 0;
        int parsedValue = std::stoi(inStr, &charsProcessed);

        if (charsProcessed < inStr.size()) {
            return false;
        }

        val = parsedValue;
        return true;
    }
    catch (const std::invalid_argument&) {
        return false;
    }
    catch (const std::out_of_range&) {
        return false;
    }
}

std::pair<int, std::string>
Utils::executeCommandStreaming(
    const std::string& command,
    const std::function<void(const std::string& line)>& onLine,
    bool includeStderr) {
#if defined(_WIN32)
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;

    HANDLE hRead = nullptr;
    HANDLE hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        return {-1, ""};
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE hNulRead = CreateFileW(
        L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE hNulWrite = nullptr;
    if (!includeStderr) {
        hNulWrite = CreateFileW(
            L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = (hNulRead != INVALID_HANDLE_VALUE) ? hNulRead : nullptr;
    si.hStdOutput = hWrite;
    si.hStdError = includeStderr
        ? hWrite
        : ((hNulWrite != INVALID_HANDLE_VALUE) ? hNulWrite : nullptr);

    std::wstring cmdLine = L"cmd.exe /s /c \"" + utf8ToWide(command) + L"\"";
    std::vector<wchar_t> mutableCmdLine(cmdLine.begin(), cmdLine.end());
    mutableCmdLine.push_back(L'\0');

    PROCESS_INFORMATION pi{};
    const BOOL created = CreateProcessW(
        nullptr,
        mutableCmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);

    CloseHandle(hWrite);
    if (hNulRead != INVALID_HANDLE_VALUE) {
        CloseHandle(hNulRead);
    }
    if (hNulWrite != nullptr && hNulWrite != INVALID_HANDLE_VALUE) {
        CloseHandle(hNulWrite);
    }

    if (!created) {
        CloseHandle(hRead);
        return {-1, ""};
    }

    std::string output;
    std::string pendingLine;
    char buffer[256];
    DWORD bytesRead = 0;

    while (ReadFile(hRead, buffer, static_cast<DWORD>(sizeof(buffer) - 1), &bytesRead, nullptr) && bytesRead > 0) {
        buffer[bytesRead] = '\0';
        output.append(buffer, bytesRead);
        if (onLine) {
            for (DWORD i = 0; i < bytesRead; ++i) {
                const char ch = buffer[i];
                if (ch == '\n' || ch == '\r') {
                    if (!pendingLine.empty()) {
                        onLine(pendingLine);
                        pendingLine.clear();
                    }
                } else {
                    pendingLine += ch;
                }
            }
        }
    }

    if (onLine && !pendingLine.empty()) {
        onLine(pendingLine);
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = static_cast<DWORD>(-1);
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hRead);

    return {static_cast<int>(exitCode), output};
#else
    const std::string effectiveCmd = includeStderr ? (command + " 2>&1") : command;
    std::string output;
    std::string pendingLine;
    char buffer[256];

    FILE* pipe = POPEN(effectiveCmd.c_str(), "r");
    if (!pipe) {
        return {-1, ""};
    }

    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        output += buffer;
        if (onLine) {
            for (const char* p = buffer; *p != '\0'; ++p) {
                if (*p == '\n' || *p == '\r') {
                    if (!pendingLine.empty()) {
                        onLine(pendingLine);
                        pendingLine.clear();
                    }
                } else {
                    pendingLine += *p;
                }
            }
        }
    }

    if (onLine && !pendingLine.empty()) {
        onLine(pendingLine);
    }

    int rawStatus = PCLOSE(pipe);
    int exitCode = (rawStatus == -1) ? -1 : (WIFEXITED(rawStatus) ? WEXITSTATUS(rawStatus) : -1);
    return {exitCode, output};
#endif
}

std::pair<int, std::string> 
Utils::executeCommand(const std::string& command, bool verbose) {
    return executeCommandStreaming(
        command,
        verbose ? [](const std::string& line) {
            std::cout << line << '\n' << std::flush;
        } : std::function<void(const std::string&)>{},
        false);
}

bool 
Utils::analyzePath(const std::string& path) {
    if(path.empty()) {
        return false;
    }

    std::filesystem::path p(path); 
    std::error_code ec;
    p = std::filesystem::absolute(p, ec);
    if (ec) {
        return false;
    }
    
    return std::filesystem::exists(p, ec) && std::filesystem::is_directory(p, ec);
}

bool 
Utils::analyzeFile(const std::string& path) {
    if(path.empty()) {
        return false;
    }

    std::filesystem::path p(path); 
    std::error_code ec;
    p = std::filesystem::absolute(p, ec);
    if (ec) {
        return false;
    }
    
    return std::filesystem::exists(p, ec) && std::filesystem::is_regular_file(p, ec);
}