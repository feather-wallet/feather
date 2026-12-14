// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#include "macoshelper.h"

#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>

#if __has_feature(objc_arc)
#error "macoshelper.mm uses manual reference counting"
#endif

void MacOSHelper::setSecureEventInput(bool enable)
{
    // Reference counted, calls must be balanced
    if (enable)
        EnableSecureEventInput();
    else
        DisableSecureEventInput();
}

long MacOSHelper::setSensitivePasteboardText(const QString &text)
{
    @autoreleasepool {
        NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
        // Keep off Universal Clipboard
        const NSInteger changeCount = [pasteboard prepareForNewContentsWithOptions:NSPasteboardContentsCurrentHostOnly];
        NSPasteboardItem *item = [[NSPasteboardItem alloc] init];
        [item setString:text.toNSString() forType:NSPasteboardTypeString];
        // http://nspasteboard.org
        [item setData:[NSData data] forType:@"org.nspasteboard.ConcealedType"];
        [item setData:[NSData data] forType:@"org.nspasteboard.TransientType"];
        [pasteboard writeObjects:@[item]];
        [item release];
        return changeCount;
    }
}

void MacOSHelper::clearPasteboardIfUnchanged(long changeCount)
{
    @autoreleasepool {
        NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
        if ([pasteboard changeCount] == changeCount)
            [pasteboard clearContents];
    }
}

void *MacOSHelper::addLockObservers(std::function<void()> callback)
{
    @autoreleasepool {
        NSNotificationCenter *center = [[NSWorkspace sharedWorkspace] notificationCenter];
        void (^block)(NSNotification *) = ^(NSNotification *) {
            callback();
        };
        NSArray *observers = @[
            [center addObserverForName:NSWorkspaceWillSleepNotification object:nil
                                 queue:[NSOperationQueue mainQueue] usingBlock:block],
            [center addObserverForName:NSWorkspaceSessionDidResignActiveNotification object:nil
                                 queue:[NSOperationQueue mainQueue] usingBlock:block],
        ];
        return [observers retain];
    }
}

void MacOSHelper::removeLockObservers(void *observers)
{
    if (!observers)
        return;

    @autoreleasepool {
        NSArray *array = static_cast<NSArray *>(observers);
        NSNotificationCenter *center = [[NSWorkspace sharedWorkspace] notificationCenter];
        for (id observer in array)
            [center removeObserver:observer];
        [array release];
    }
}
