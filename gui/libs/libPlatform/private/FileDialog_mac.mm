// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#import <AppKit/AppKit.h>

#include "libPlatform/public/FileDialog.h"

namespace {
std::optional<std::string>
runMacOpenPanel(const std::string& initialDir, bool chooseFiles, bool chooseDirectories) {
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        [panel setCanChooseFiles:chooseFiles ? YES : NO];
        [panel setCanChooseDirectories:chooseDirectories ? YES : NO];
        [panel setAllowsMultipleSelection:NO];
        [panel setCanCreateDirectories:chooseDirectories ? YES : NO];

        if (!initialDir.empty()) {
            NSString* nsDir = [NSString stringWithUTF8String:initialDir.c_str()];
            if (nsDir) {
                [panel setDirectoryURL:[NSURL fileURLWithPath:nsDir isDirectory:YES]];
            }
        }

        if (@available(macOS 14.0, *)) {
            [NSApp activate];
        }
        if ([panel runModal] == NSModalResponseOK) {
            NSURL* url = [[panel URLs] firstObject];
            if (url && [url path]) {
                return std::string([[url path] UTF8String]);
            }
        }
    }
    return std::nullopt;
}
} // namespace

std::optional<std::string>
FileDialog::selectDirectory(const std::string& initialDir) {
    return runMacOpenPanel(initialDir, false, true);
}

std::optional<std::string>
FileDialog::selectFile(const std::string& initialDir) {
    return runMacOpenPanel(initialDir, true, false);
}
