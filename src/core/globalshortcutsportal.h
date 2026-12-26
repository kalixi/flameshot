// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QString>

class QDBusServiceWatcher;
class QEventLoop;
class QTimer;

class GlobalShortcutsPortal : public QObject
{
    Q_OBJECT

public:
    explicit GlobalShortcutsPortal(QObject* parent = nullptr);
    void start();
    void apply();
    QString status();
    QString listShortcuts();
    QString sessionHandle() const { return m_sessionHandle; }
    bool isBound() const { return m_bound; }

private slots:
    void onSessionResponse(const QDBusMessage& message);
    void onBindResponse(const QDBusMessage& message);
    void onListResponse(const QDBusMessage& message);
    void onActivated(const QDBusMessage& message);
    void onPortalRegistered();
    void onPortalUnregistered();
    void retry();

private:
    QString requestPath(const QString& token) const;
    QString stateName() const;
    void registerApplication();
    void createSession();
    void bindShortcuts(const QString& sessionHandle);
    void scheduleRetry();

    QDBusConnection m_bus;
    QDBusServiceWatcher* m_watcher = nullptr;
    QTimer* m_retryTimer = nullptr;
    QEventLoop* m_listLoop = nullptr;
    QString m_sessionHandle;
    QString m_lastError;
    QString m_listError;
    int m_token = 0;
    bool m_started = false;
    bool m_binding = false;
    bool m_bound = false;
    bool m_activatedConnected = false;
};
