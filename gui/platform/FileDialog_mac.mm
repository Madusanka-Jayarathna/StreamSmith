// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#import <AppKit/AppKit.h>

#include "gui/platform/FileDialog.h"

std::optional<std::string>
FileDialog::selectDirectory(const std::string& initialDir) {
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        [panel setCanChooseFiles:NO];
        [panel setCanChooseDirectories:YES];
        [panel setAllowsMultipleSelection:NO];
        [panel setCanCreateDirectories:YES];

        if (!initialDir.empty()) {
            NSString* nsDir = [NSString stringWithUTF8String:initialDir.c_str()];
            if (nsDir) {
                [panel setDirectoryURL:[NSURL fileURLWithPath:nsDir isDirectory:YES]];
            }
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
