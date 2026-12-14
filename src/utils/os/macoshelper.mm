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
