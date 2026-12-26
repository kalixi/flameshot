// SPDX-License-Identifier: GPL-3.0-or-later

#include "globalshortcutsportal.h"

#include "core/flameshot.h"
#include "utils/confighandler.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QEventLoop>
#include <QList>
#include <QPair>
#include <QTimer>
#include <QVariantMap>

namespace {

constexpr auto kPortalService = "org.freedesktop.portal.Desktop";
constexpr auto kPortalPath = "/org/freedesktop/portal/desktop";
constexpr auto kGlobalShortcutsInterface =
  "org.freedesktop.portal.GlobalShortcuts";
constexpr auto kRequestInterface = "org.freedesktop.portal.Request";
constexpr auto kSessionInterface = "org.freedesktop.portal.Session";
constexpr auto kRegistryInterface = "org.freedesktop.host.portal.Registry";
constexpr auto kAppId = "org.woodyshot.Woodyshot";
constexpr auto kScreenshotId = "TAKE_SCREENSHOT";
constexpr auto kPinId = "TAKE_SCREENSHOT_PIN";

using PortalShortcuts = QList<QPair<QString, QVariantMap>>;

QString preferredTrigger(const QString& shortcut)
{
    if (shortcut.isEmpty()) {
        return {};
    }

    QStringList parts = shortcut.split('+', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {};
    }

    QString key = parts.takeLast().trimmed();
    QStringList modifiers;
    for (const QString& part : parts) {
        const QString modifier = part.trimmed().toUpper();
        if (modifier == QLatin1String("CTRL") ||
            modifier == QLatin1String("CONTROL")) {
            modifiers << QStringLiteral("CTRL");
        } else if (modifier == QLatin1String("ALT")) {
            modifiers << QStringLiteral("ALT");
        } else if (modifier == QLatin1String("SHIFT")) {
            modifiers << QStringLiteral("SHIFT");
        } else if (modifier == QLatin1String("META") ||
                   modifier == QLatin1String("SUPER") ||
                   modifier == QLatin1String("WIN")) {
            modifiers << QStringLiteral("LOGO");
        }
    }

    if (key.size() == 1 && key.at(0).isLetter()) {
        key = key.toLower();
    }
    if (key == QLatin1String("Enter")) {
        key = QStringLiteral("Return");
    }

    modifiers << key;
    return modifiers.join('+');
}

} // namespace

GlobalShortcutsPortal::GlobalShortcutsPortal(QObject* parent)
  : QObject(parent)
  , m_bus(QDBusConnection::sessionBus())
{
    m_watcher = new QDBusServiceWatcher(
      QString::fromLatin1(kPortalService),
      m_bus,
      QDBusServiceWatcher::WatchForRegistration |
        QDBusServiceWatcher::WatchForUnregistration,
      this);
    connect(m_watcher,
            &QDBusServiceWatcher::serviceRegistered,
            this,
            &GlobalShortcutsPortal::onPortalRegistered);
    connect(m_watcher,
            &QDBusServiceWatcher::serviceUnregistered,
            this,
            &GlobalShortcutsPortal::onPortalUnregistered);

    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    m_retryTimer->setInterval(5000);
    connect(m_retryTimer, &QTimer::timeout, this, &GlobalShortcutsPortal::retry);
}

void GlobalShortcutsPortal::start()
{
    if (!m_bus.isConnected()) {
        m_lastError = tr("D-Bus session bus is not available");
        scheduleRetry();
        return;
    }
    if (m_started) {
        return;
    }
    m_started = true;
    m_lastError.clear();
    qDBusRegisterMetaType<QPair<QString, QVariantMap>>();
    qDBusRegisterMetaType<PortalShortcuts>();
    registerApplication();
    createSession();
}

void GlobalShortcutsPortal::apply()
{
    if (!m_sessionHandle.isEmpty() && m_bus.isConnected()) {
        QDBusMessage close = QDBusMessage::createMethodCall(
          QString::fromLatin1(kPortalService),
          m_sessionHandle,
          QString::fromLatin1(kSessionInterface),
          QStringLiteral("Close"));
        m_bus.call(close);
    }
    m_sessionHandle.clear();
    m_started = false;
    m_binding = false;
    m_bound = false;
    m_lastError.clear();
    m_retryTimer->stop();
    start();
}

QString GlobalShortcutsPortal::status()
{
    QStringList lines;
    lines << tr("D-Bus: %1")
               .arg(m_bus.isConnected() ? tr("connected") : tr("disconnected"));
    lines << tr("Session: %1")
               .arg(m_sessionHandle.isEmpty() ? tr("none") : m_sessionHandle);
    lines << tr("State: %1").arg(stateName());
    if (!m_sessionHandle.isEmpty()) {
        lines << tr("Portal shortcuts: %1").arg(listShortcuts());
    }
    if (!m_lastError.isEmpty()) {
        lines << tr("Last error: %1").arg(m_lastError);
    }
    return lines.join('\n');
}

QString GlobalShortcutsPortal::listShortcuts()
{
    if (m_sessionHandle.isEmpty()) {
        return tr("no active session");
    }
    if (!m_bus.isConnected()) {
        return tr("D-Bus session bus is not available");
    }

    const QString token = QStringLiteral("woodyshot_list%1").arg(++m_token);
    const QString request = requestPath(token);
    m_bus.connect(kPortalService,
                  request,
                  kRequestInterface,
                  QStringLiteral("Response"),
                  this,
                  SLOT(onListResponse(QDBusMessage)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    QDBusMessage call = QDBusMessage::createMethodCall(
      kPortalService,
      kPortalPath,
      kGlobalShortcutsInterface,
      QStringLiteral("ListShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(m_sessionHandle)) << options;
    const QDBusMessage reply = m_bus.call(call, QDBus::Block, 3000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        return reply.errorMessage();
    }
    if (reply.arguments().isEmpty()) {
        return tr("ListShortcuts returned no request handle");
    }

    const QString handle =
      reply.arguments().constFirst().value<QDBusObjectPath>().path();
    if (!handle.isEmpty() && handle != request) {
        m_bus.connect(kPortalService,
                      handle,
                      kRequestInterface,
                      QStringLiteral("Response"),
                      this,
                      SLOT(onListResponse(QDBusMessage)));
    }

    m_listError.clear();
    QEventLoop loop;
    m_listLoop = &loop;
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    m_listLoop = nullptr;
    if (!m_listError.isEmpty()) {
        return m_listError;
    }
    return QStringLiteral("(no response)");
}

void GlobalShortcutsPortal::onListResponse(const QDBusMessage& message)
{
    if (!m_listLoop) {
        return;
    }
    if (message.arguments().size() < 2) {
        m_listError = tr("ListShortcuts returned an invalid response");
        m_listLoop->quit();
        return;
    }
    const uint response = message.arguments().at(0).toUInt();
    if (response != 0) {
        m_listError = tr("ListShortcuts failed: %1").arg(response);
        m_listLoop->quit();
        return;
    }

    const QVariantMap results =
      qdbus_cast<QVariantMap>(message.arguments().at(1));
    const QVariant shortcutsValue = results.value(QStringLiteral("shortcuts"));
    const PortalShortcuts shortcuts =
      qdbus_cast<PortalShortcuts>(shortcutsValue);
    QStringList entries;
    for (const auto& shortcut : shortcuts) {
        const QVariantMap options = shortcut.second;
        QString trigger =
          options.value(QStringLiteral("trigger_description")).toString();
        if (trigger.isEmpty()) {
            trigger =
              options.value(QStringLiteral("description")).toString();
        }
        entries << QStringLiteral("%1=%2")
                     .arg(shortcut.first,
                          trigger.isEmpty() ? tr("unassigned") : trigger);
    }
    if (entries.isEmpty()) {
        m_listError = tr("no shortcuts are currently registered");
    } else {
        m_listError = entries.join(QStringLiteral(", "));
    }
    m_listLoop->quit();
}

QString GlobalShortcutsPortal::stateName() const
{
    if (m_bound) {
        return tr("bound");
    }
    if (m_binding) {
        return tr("binding");
    }
    if (!m_sessionHandle.isEmpty()) {
        return tr("session ready");
    }
    if (m_started) {
        return tr("starting");
    }
    if (!m_lastError.isEmpty()) {
        return tr("failed");
    }
    return tr("idle");
}

void GlobalShortcutsPortal::scheduleRetry()
{
    if (!m_retryTimer->isActive()) {
        m_retryTimer->start();
    }
}

void GlobalShortcutsPortal::onPortalRegistered()
{
    if (!m_started && m_sessionHandle.isEmpty()) {
        start();
    }
}

void GlobalShortcutsPortal::onPortalUnregistered()
{
    m_started = false;
    m_binding = false;
    m_bound = false;
    m_sessionHandle.clear();
    m_lastError = tr("Global shortcuts portal is not running");
}

void GlobalShortcutsPortal::retry()
{
    if (!m_started && m_sessionHandle.isEmpty()) {
        start();
    } else if (!m_bound && !m_binding && !m_sessionHandle.isEmpty()) {
        bindShortcuts(m_sessionHandle);
    }
}

void GlobalShortcutsPortal::registerApplication()
{
    QDBusMessage call = QDBusMessage::createMethodCall(
      QString::fromLatin1(kPortalService),
      QString::fromLatin1(kPortalPath),
      QString::fromLatin1(kRegistryInterface),
      QStringLiteral("Register"));
    call << QString::fromLatin1(kAppId) << QVariantMap();
    const QDBusMessage reply = m_bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (reply.errorMessage().contains(
              QStringLiteral("Connection already associated with an "
                             "application ID"),
              Qt::CaseInsensitive)) {
            return;
        }
        qWarning() << "Failed to register the portal application id:"
                   << reply.errorMessage();
    }
}

QString GlobalShortcutsPortal::requestPath(const QString& token) const
{
    QString sender = m_bus.baseService();
    if (sender.startsWith(':')) {
        sender.remove(0, 1);
    }
    sender.replace('.', '_');
    return QStringLiteral(
             "/org/freedesktop/portal/desktop/request/%1/%2")
      .arg(sender, token);
}

void GlobalShortcutsPortal::createSession()
{
    const QString token = QStringLiteral("woodyshot%1").arg(++m_token);
    const QString request = requestPath(token);
    m_bus.connect(kPortalService,
                  request,
                  kRequestInterface,
                  QStringLiteral("Response"),
                  this,
                  SLOT(onSessionResponse(QDBusMessage)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("session_handle_token"),
                   QStringLiteral("woodyshot%1").arg(m_token));

    QDBusMessage call = QDBusMessage::createMethodCall(
      kPortalService,
      kPortalPath,
      kGlobalShortcutsInterface,
      QStringLiteral("CreateSession"));
    call << options;

    const QDBusMessage reply = m_bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        m_lastError = reply.errorMessage();
        qWarning() << "Global shortcuts portal is unavailable:" << m_lastError;
        m_started = false;
        scheduleRetry();
        return;
    }
    if (reply.arguments().isEmpty()) {
        m_lastError = tr("CreateSession returned no request handle");
        m_started = false;
        scheduleRetry();
        return;
    }

    const QString handle =
      reply.arguments().constFirst().value<QDBusObjectPath>().path();
    if (!handle.isEmpty() && handle != request) {
        m_bus.connect(kPortalService,
                      handle,
                      kRequestInterface,
                      QStringLiteral("Response"),
                      this,
                      SLOT(onSessionResponse(QDBusMessage)));
    }
}

void GlobalShortcutsPortal::onSessionResponse(const QDBusMessage& message)
{
    if (message.arguments().size() < 2) {
        return;
    }

    const uint response = message.arguments().at(0).toUInt();
    if (response != 0) {
        m_lastError =
          tr("Failed to create a global shortcuts session: %1").arg(response);
        qWarning() << m_lastError;
        m_started = false;
        scheduleRetry();
        return;
    }

    const QVariantMap results =
      qdbus_cast<QVariantMap>(message.arguments().at(1));
    const QVariant handle = results.value(QStringLiteral("session_handle"));
    QString sessionHandle = handle.toString();
    if (sessionHandle.isEmpty() && handle.canConvert<QDBusObjectPath>()) {
        sessionHandle = handle.value<QDBusObjectPath>().path();
    }
    if (sessionHandle.isEmpty()) {
        m_lastError = tr("Global shortcuts portal returned no session handle");
        qWarning() << m_lastError;
        m_started = false;
        scheduleRetry();
        return;
    }

    m_sessionHandle = sessionHandle;
    // The portal emits Activated on the desktop object path with our unique
    // connection as the destination, not on the session object path.
    if (!m_activatedConnected) {
        m_bus.connect(QString(),
                      kPortalPath,
                      kGlobalShortcutsInterface,
                      QStringLiteral("Activated"),
                      this,
                      SLOT(onActivated(QDBusMessage)));
        m_activatedConnected = true;
    }
    bindShortcuts(m_sessionHandle);
}

void GlobalShortcutsPortal::bindShortcuts(const QString& sessionHandle)
{
    const QString token = QStringLiteral("woodyshot_bind%1").arg(++m_token);
    const QString request = requestPath(token);
    m_bus.connect(kPortalService,
                  request,
                  kRequestInterface,
                  QStringLiteral("Response"),
                  this,
                  SLOT(onBindResponse(QDBusMessage)));

    PortalShortcuts shortcuts;
    auto addShortcut = [&shortcuts](const QString& id,
                                    const QString& description,
                                    const QString& shortcut) {
        QVariantMap options;
        options.insert(QStringLiteral("description"), description);
        const QString trigger = preferredTrigger(shortcut);
        if (!trigger.isEmpty()) {
            options.insert(QStringLiteral("preferred_trigger"), trigger);
        }
        shortcuts.append(qMakePair(id, options));
    };

    ConfigHandler config;
    addShortcut(QStringLiteral("TAKE_SCREENSHOT"),
                tr("Capture screen"),
                config.shortcut(QStringLiteral("TAKE_SCREENSHOT")));
    addShortcut(QStringLiteral("TAKE_SCREENSHOT_PIN"),
                tr("Capture screen and pin"),
                config.shortcut(QStringLiteral("TAKE_SCREENSHOT_PIN")));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);

    QDBusMessage call = QDBusMessage::createMethodCall(
      kPortalService,
      kPortalPath,
      kGlobalShortcutsInterface,
      QStringLiteral("BindShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(sessionHandle))
         << QVariant::fromValue(shortcuts) << QStringLiteral("") << options;

    m_binding = true;
    const QDBusMessage reply = m_bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        m_lastError = reply.errorMessage();
        qWarning() << "Failed to bind global shortcuts:" << m_lastError;
        m_started = false;
        m_binding = false;
        scheduleRetry();
    }
}

void GlobalShortcutsPortal::onBindResponse(const QDBusMessage& message)
{
    m_binding = false;
    if (message.arguments().size() < 2) {
        m_lastError = tr("BindShortcuts returned an invalid response");
        return;
    }
    const uint response = message.arguments().at(0).toUInt();
    if (response != 0) {
        m_bound = false;
        m_lastError =
          tr("Failed to bind global shortcuts: %1").arg(response);
        qWarning() << m_lastError;
        return;
    }
    m_bound = true;
    m_lastError.clear();
    qInfo() << "Global shortcuts bound";
}

void GlobalShortcutsPortal::onActivated(const QDBusMessage& message)
{
    if (message.arguments().size() < 2) {
        return;
    }

    const QString id = message.arguments().at(1).toString();
    if (id == QLatin1String(kScreenshotId)) {
        qInfo() << "Global shortcut activated: take screenshot";
        Flameshot::instance()->gui();
    } else if (id == QLatin1String(kPinId)) {
        qInfo() << "Global shortcut activated: take screenshot and pin";
        Flameshot::instance()->captureAndPin();
    }
}
