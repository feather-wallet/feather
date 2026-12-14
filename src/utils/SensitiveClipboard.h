// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#ifndef FEATHER_SENSITIVECLIPBOARD_H
#define FEATHER_SENSITIVECLIPBOARD_H

#include <QString>

class QWidget;

namespace SensitiveClipboard
{
    constexpr int clearDelaySeconds = 60;

    bool copy(const QString &text);

    void protectCopy(QWidget *widget);

    QString clearNotice(bool clearScheduled);
}

#endif // FEATHER_SENSITIVECLIPBOARD_H
