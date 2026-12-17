// Copyright (c) 2026 Madusanka Jayarathna. All rights reserved.
// Use of this source code is governed by the MIT license.

#import <AppKit/AppKit.h>

#include "libPlatform/private/AppIconData.h"
#include "libPlatform/public/AppIcon.h"

void
AppIcon::applyPlatformAppIcon() {
    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        NSData* data = [NSData dataWithBytesNoCopy:const_cast<std::uint8_t*>(kAppIconPng)
                                            length:kAppIconPngSize
                                      freeWhenDone:NO];
        NSImage* image = [[NSImage alloc] initWithData:data];
        if (app && image) {
            [app setApplicationIconImage:image];
        }
    }
}
