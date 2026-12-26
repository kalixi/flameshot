// SPDX-License-Identifier: GPL-3.0-or-later

#include "globalshortcutsportal.h"

#include "core/flameshot.h"
#include "utils/confighandler.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDebug>
#include <QList>
#include <QPair>
#include <QVariantMap>

namespace {

constexpr auto kPortalService = "org.freedesktop.portal.Desktop";
constexpr auto kPortalPath = "/org/freedesktop/portal/desktop";
constexpr auto kGlobalShortcutsInterface =
  "org.freedesktop.portal.GlobalShortcuts";
constexpr auto kRequestInterface = "org.freedesktop.portal.Request";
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
}

void GlobalShortcutsPortal::start()
{
    if (m_started || !m_bus.isConnected()) {
        return;
    }
    m_started = true;
    qDBusRegisterMetaType<QPair<QString, QVariantMap>>();
    qDBusRegisterMetaType<PortalShortcuts>();
    createSession();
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
        qWarning() << "Global shortcuts portal is unavailable:"
                   << reply.errorMessage();
        return;
    }
    if (reply.arguments().isEmpty()) {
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
        qWarning() << "Failed to create a global shortcuts session:"
                   << response;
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
        qWarning() << "Global shortcuts portal returned no session handle";
        return;
    }

    m_sessionHandle = sessionHandle;
    // The portal emits Activated on the desktop object path with our unique
    // connection as the destination, not on the session object path.
    m_bus.connect(QString(),
                  kPortalPath,
                  kGlobalShortcutsInterface,
                  QStringLiteral("Activated"),
                  this,
                  SLOT(onActivated(QDBusMessage)));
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

    addShortcut(QStringLiteral("TAKE_SCREENSHOT"),
                tr("Capture screen"),
                ConfigHandler().shortcut(QStringLiteral("TAKE_SCREENSHOT")));
    addShortcut(QStringLiteral("TAKE_SCREENSHOT_PIN"),
                tr("Capture screen and pin"),
                ConfigHandler().shortcut(
                  QStringLiteral("TAKE_SCREENSHOT_PIN")));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);

    QDBusMessage call = QDBusMessage::createMethodCall(
      kPortalService,
      kPortalPath,
      kGlobalShortcutsInterface,
      QStringLiteral("BindShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(sessionHandle))
         << QVariant::fromValue(shortcuts) << QStringLiteral("") << options;

    const QDBusMessage reply = m_bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning() << "Failed to bind global shortcuts:" << reply.errorMessage();
    }
}

void GlobalShortcutsPortal::onBindResponse(const QDBusMessage& message)
{
    if (message.arguments().size() < 2) {
        return;
    }
    const uint response = message.arguments().at(0).toUInt();
    if (response != 0) {
        qWarning() << "Failed to bind global shortcuts:" << response;
    }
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
