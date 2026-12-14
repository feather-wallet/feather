// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#ifndef FEATHER_MACOSHELPER_H
#define FEATHER_MACOSHELPER_H

#include <functional>

#include <QString>

class MacOSHelper
{
public:
    static void setSecureEventInput(bool enable);
    static long setSensitivePasteboardText(const QString &text);
    static void clearPasteboardIfUnchanged(long changeCount);
    static void *addLockObservers(std::function<void()> callback);
    static void removeLockObservers(void *observers);
};

#endif // FEATHER_MACOSHELPER_H
