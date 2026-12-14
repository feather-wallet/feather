// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#include "SensitiveClipboard.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextEdit>
#include <QTimer>

#include "config.h"

#ifdef Q_OS_MACOS
#include "utils/os/macoshelper.h"
#else
#include <QCryptographicHash>
#include <QMimeData>
#endif

namespace {

#ifndef Q_OS_MACOS
QMimeData *sensitiveMimeData(const QString &text) {
    auto *mimeData = new QMimeData;
    mimeData->setText(text);
#if defined(Q_OS_WIN)
    // https://learn.microsoft.com/en-us/windows/win32/dataxchg/clipboard-formats#cloud-clipboard-and-clipboard-history-formats
    mimeData->setData(QStringLiteral("ExcludeClipboardContentFromMonitorProcessing"), QByteArrayLiteral("1"));
    mimeData->setData(QStringLiteral("CanIncludeInClipboardHistory"), QByteArray(4, '\0'));
    mimeData->setData(QStringLiteral("CanUploadToCloudClipboard"), QByteArray(4, '\0'));
#elif defined(Q_OS_UNIX)
    // KDE Klipper
    mimeData->setData(QStringLiteral("x-kde-passwordManagerHint"), QByteArrayLiteral("secret"));
#endif
    return mimeData;
}

// Reading a clipboard owned by another app can block
bool ownershipLost(const QClipboard *clipboard, QClipboard::Mode mode) {
    static const bool reportsOwnership = QGuiApplication::platformName() == QStringLiteral("xcb")
        || QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))
        || QGuiApplication::platformName() == QStringLiteral("windows");
    if (!reportsOwnership) {
        return false;
    }
    return mode == QClipboard::Clipboard ? !clipboard->ownsClipboard() : !clipboard->ownsSelection();
}

QByteArray hashText(const QString &text) {
    return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256);
}
#endif

class SensitiveClipboardGuard : public QObject
{
public:
    static SensitiveClipboardGuard &instance() {
        static auto *guard = new SensitiveClipboardGuard(qApp);
        return *guard;
    }

#ifdef Q_OS_MACOS
    void track(long changeCount, int delaySeconds) {
        m_changeCount = changeCount;
        this->start(delaySeconds);
    }
#else
    void track(const QString &text, int delaySeconds) {
        m_hash = hashText(text);
        this->start(delaySeconds);
    }
#endif

    void clearIfUnchanged() {
        m_timer.stop();
        if (!m_pending) {
            return;
        }
        m_pending = false;

#ifdef Q_OS_MACOS
        MacOSHelper::clearPasteboardIfUnchanged(m_changeCount);
#else
        QClipboard *clipboard = QGuiApplication::clipboard();
        for (const QClipboard::Mode mode : {QClipboard::Clipboard, QClipboard::Selection}) {
            if (mode == QClipboard::Selection && !clipboard->supportsSelection()) {
                continue;
            }
            if (!ownershipLost(clipboard, mode) && hashText(clipboard->text(mode)) == m_hash) {
                clipboard->clear(mode);
            }
        }
        m_hash.clear();
#endif
    }

private:
    explicit SensitiveClipboardGuard(QObject *parent)
        : QObject(parent)
    {
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, &SensitiveClipboardGuard::clearIfUnchanged);
        connect(qApp, &QCoreApplication::aboutToQuit, this, &SensitiveClipboardGuard::clearIfUnchanged);
    }

    void start(int delaySeconds) {
        m_pending = delaySeconds > 0;
        if (m_pending) {
            m_timer.start(delaySeconds * 1000);
        } else {
            m_timer.stop();
        }
    }

    QTimer m_timer;
    bool m_pending = false;
#ifdef Q_OS_MACOS
    long m_changeCount = 0;
#else
    QByteArray m_hash;
#endif
};

QString selectedText(QWidget *widget) {
    QString text;
    if (auto *label = qobject_cast<QLabel *>(widget)) {
        text = label->selectedText();
    } else if (auto *lineEdit = qobject_cast<QLineEdit *>(widget)) {
        if (lineEdit->echoMode() == QLineEdit::Normal) {
            text = lineEdit->selectedText();
        }
    } else if (auto *plainTextEdit = qobject_cast<QPlainTextEdit *>(widget)) {
        text = plainTextEdit->textCursor().selectedText();
    } else if (auto *textEdit = qobject_cast<QTextEdit *>(widget)) {
        text = textEdit->textCursor().selectedText();
    }
    // selectedText() uses U+2029 instead of newlines
    text.replace(QChar::ParagraphSeparator, '\n');
    text.replace(QChar::LineSeparator, '\n');
    return text;
}

void selectAll(QWidget *widget) {
    if (auto *label = qobject_cast<QLabel *>(widget)) {
        label->setSelection(0, label->text().size());
    } else if (auto *lineEdit = qobject_cast<QLineEdit *>(widget)) {
        lineEdit->selectAll();
    } else if (auto *plainTextEdit = qobject_cast<QPlainTextEdit *>(widget)) {
        plainTextEdit->selectAll();
    } else if (auto *textEdit = qobject_cast<QTextEdit *>(widget)) {
        textEdit->selectAll();
    }
}

bool isCopyShortcut(QEvent *event) {
    auto *keyEvent = static_cast<QKeyEvent *>(event);
    return keyEvent->matches(QKeySequence::Copy) || keyEvent->matches(QKeySequence::Cut);
}

class SensitiveCopyFilter : public QObject
{
public:
    explicit SensitiveCopyFilter(QWidget *widget)
        : QObject(widget)
        , m_widget(widget)
    {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        Q_UNUSED(watched)
        if (!m_widget) {
            return false;
        }

        switch (event->type()) {
            case QEvent::ShortcutOverride: {
                if (isCopyShortcut(event)) {
                    event->accept();
                    return true;
                }
                break;
            }
            case QEvent::KeyPress: {
                if (isCopyShortcut(event)) {
                    this->copySelection();
                    return true;
                }
                break;
            }
            case QEvent::ContextMenu: {
                auto *menuEvent = static_cast<QContextMenuEvent *>(event);
                this->showContextMenu(menuEvent->globalPos());
                return true;
            }
            default:
                break;
        }
        return false;
    }

private:
    void copySelection() {
        const QString text = selectedText(m_widget);
        if (!text.isEmpty()) {
            SensitiveClipboard::copy(text);
        }
    }

    void showContextMenu(const QPoint &globalPos) {
        QMenu menu(m_widget);
        QAction *copyAction = menu.addAction("Copy", this, &SensitiveCopyFilter::copySelection);
        copyAction->setShortcut(QKeySequence::Copy);
        copyAction->setEnabled(!selectedText(m_widget).isEmpty());
        menu.addSeparator();
        QAction *selectAllAction = menu.addAction("Select All", this, [this]{ selectAll(m_widget); });
        selectAllAction->setShortcut(QKeySequence::SelectAll);
        menu.exec(globalPos);
    }

    QPointer<QWidget> m_widget;
};

} // namespace

namespace SensitiveClipboard
{

bool copy(const QString &text) {
    QClipboard *clipboard = QApplication::clipboard();
    if (!clipboard) {
        qWarning() << "Unable to access clipboard";
        return false;
    }

    const int delay = conf()->get(Config::clearSecretsFromClipboard).toBool() ? clearDelaySeconds : 0;

#ifdef Q_OS_MACOS
    // Qt can't set pasteboard options
    const long changeCount = MacOSHelper::setSensitivePasteboardText(text);
    SensitiveClipboardGuard::instance().track(changeCount, delay);
#else
    // Each mode takes ownership of its own QMimeData
    clipboard->setMimeData(sensitiveMimeData(text), QClipboard::Clipboard);
    if (clipboard->supportsSelection()) {
        clipboard->setMimeData(sensitiveMimeData(text), QClipboard::Selection);
    }
    SensitiveClipboardGuard::instance().track(text, delay);
#endif

    return delay > 0;
}

void protectCopy(QWidget *widget) {
    if (!widget) {
        return;
    }

    auto *filter = new SensitiveCopyFilter(widget);
    widget->installEventFilter(filter);
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(widget)) {
        scrollArea->viewport()->installEventFilter(filter);
    }
}

QString clearNotice(bool clearScheduled) {
    if (!clearScheduled) {
        return {};
    }
    return QString("Feather will clear the clipboard in %1 seconds, unless something else was copied since.")
            .arg(clearDelaySeconds);
}

}
