// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QString>

class GlobalShortcutsPortal : public QObject
{
    Q_OBJECT

public:
    explicit GlobalShortcutsPortal(QObject* parent = nullptr);
    void start();

private slots:
    void onSessionResponse(const QDBusMessage& message);
    void onBindResponse(const QDBusMessage& message);
    void onActivated(const QDBusMessage& message);

private:
    QString requestPath(const QString& token) const;
    void createSession();
    void bindShortcuts(const QString& sessionHandle);

    QDBusConnection m_bus;
    QString m_sessionHandle;
    int m_token = 0;
    bool m_started = false;
};
