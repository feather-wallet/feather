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
