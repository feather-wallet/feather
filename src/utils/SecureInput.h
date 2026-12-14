// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#ifndef FEATHER_SECUREINPUT_H
#define FEATHER_SECUREINPUT_H

#include <QObject>

class QWidget;

class SecureInput : public QObject
{
    Q_OBJECT

public:
    static void install();
    static void setSensitive(QWidget *widget, bool sensitive = true);

private:
    explicit SecureInput(QObject *parent);
    ~SecureInput() override;

    void update();
    static bool isSensitive(const QWidget *widget);

    bool m_enabled = false;
};

#endif // FEATHER_SECUREINPUT_H
