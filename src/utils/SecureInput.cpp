// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#include "SecureInput.h"

#include <QApplication>
#include <QLineEdit>
#include <QWidget>

#ifdef Q_OS_MACOS
#include "utils/os/macoshelper.h"
#endif

namespace {
    const char SensitiveProperty[] = "feather_secureInput";
}

void SecureInput::install() {
#ifdef Q_OS_MACOS
    static SecureInput *instance = nullptr;
    if (!instance && qApp) {
        instance = new SecureInput(qApp);
    }
#endif
}

void SecureInput::setSensitive(QWidget *widget, bool sensitive) {
    if (widget) {
        widget->setProperty(SensitiveProperty, sensitive);
    }
}

SecureInput::SecureInput(QObject *parent)
    : QObject(parent)
{
    connect(qApp, &QApplication::focusChanged, this, &SecureInput::update);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, &SecureInput::update);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]{
        disconnect(qApp, nullptr, this, nullptr);
        if (m_enabled) {
            m_enabled = false;
#ifdef Q_OS_MACOS
            MacOSHelper::setSecureEventInput(false);
#endif
        }
    });
}

SecureInput::~SecureInput() {
    if (m_enabled) {
        m_enabled = false;
#ifdef Q_OS_MACOS
        MacOSHelper::setSecureEventInput(false);
#endif
    }
}

bool SecureInput::isSensitive(const QWidget *widget) {
    if (!widget) {
        return false;
    }

    if (widget->property(SensitiveProperty).toBool()) {
        return true;
    }

    if (auto *lineEdit = qobject_cast<const QLineEdit *>(widget)) {
        return lineEdit->echoMode() != QLineEdit::Normal && !lineEdit->isReadOnly();
    }

    return false;
}

void SecureInput::update() {
    const bool active = QGuiApplication::applicationState() == Qt::ApplicationActive;
    const bool enable = active && isSensitive(QApplication::focusWidget());
    if (enable == m_enabled) {
        return;
    }

    m_enabled = enable;
#ifdef Q_OS_MACOS
    MacOSHelper::setSecureEventInput(enable);
#endif
}
