// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "cli/commandlineparser.h"
#include "config/cacheutils.h"
#include "config/styleoverride.h"
#include "core/capturerequest.h"
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/filenamehandler.h"
#include "utils/pathinfo.h"
#include "utils/systemdinstaller.h"
#include "utils/valuehandler.h"

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include "core/flameshotdbusadapter.h"
#include <QDBusConnection>
#include <QDBusMessage>
#endif

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QLibraryInfo>
#include <QSharedMemory>
#include <QTimer>
#include <QTranslator>
#include <QVariantMap>

// Required for saving button list QList<CaptureTool::Type>
Q_DECLARE_METATYPE(QList<int>)

int requestCaptureAndWait(const CaptureRequest& req)
{
    Flameshot* flameshot = Flameshot::instance();
    flameshot->requestCapture(req);
    QObject::connect(
      flameshot, &Flameshot::captureTaken, qApp, [&](const QPixmap&) {
#if defined(Q_OS_MACOS)
          // Only useful on MacOS because each instance hosts its own widgets
          if (!FlameshotDaemon::isThisInstanceHostingWidgets()) {
              qApp->exit(0);
          }
#else
        // if this instance is not daemon, make sure it exit after capture finish
        if (FlameshotDaemon::instance() == nullptr && !Flameshot::instance()->haveExternalWidget()) {
            qApp->exit(E_OK);
        }
#endif
      });
    QObject::connect(flameshot, &Flameshot::captureFailed, qApp, []() {
        AbstractLogger::Target logTarget = static_cast<AbstractLogger::Target>(
          ConfigHandler().showAbortNotification()
            ? AbstractLogger::Target::Default
            : AbstractLogger::Target::Default &
                ~AbstractLogger::Target::Notification);
        AbstractLogger::info(logTarget) << "Screenshot aborted.";
        qApp->exit(E_ABORTED);
    });
    return qApp->exec();
}

QSharedMemory* guiMutexLock()
{
    QString key = "org.woodyshot.Woodyshot-" APP_VERSION;
    auto* shm = new QSharedMemory(key);
#ifdef Q_OS_UNIX
    // Destroy shared memory if the last instance crashed on Unix
    shm->attach();
    delete shm;
    shm = new QSharedMemory(key);
#endif
    if (!shm->create(1)) {
        delete shm;
        return nullptr;
    }
    return shm;
}

QSharedMemory* daemonMutexLock()
{
    QString key = "org.woodyshot.WoodyshotDaemon-" APP_VERSION;
    auto* shm = new QSharedMemory(key);
#ifdef Q_OS_UNIX
    shm->attach();
    delete shm;
    shm = new QSharedMemory(key);
#endif
    if (!shm->create(1)) {
        delete shm;
        return nullptr;
    }
    return shm;
}

void configureTranslation(QTranslator& translator, QTranslator& qtTranslator)
{
    bool foundTranslation;
    // Configure translations
    for (const QString& path : PathInfo::translationsPaths()) {
        if (ConfigHandler().uiLanguage() == QStringLiteral("auto")) {
            // Load language, which was detected from the system
            foundTranslation =
              translator.load(QLocale(),
                              QStringLiteral("Internationalization"),
                              QStringLiteral("_"),
                              path);
            if (!foundTranslation) {
                // Neither the exact locale nor the bare language is shipped
                // (it_CH with only it_IT available): take any translation
                // of the same language rather than falling back to English.
                QString language = QLocale().name().section('_', 0, 0);
                QStringList sameLanguage = QDir(path).entryList(
                  { QStringLiteral("Internationalization_%1_*.qm")
                      .arg(language) },
                  QDir::Files);
                foundTranslation =
                  !sameLanguage.isEmpty() &&
                  translator.load(sameLanguage.constFirst(), path);
            }
        } else {
            // Load language from settings
            foundTranslation =
              translator.load(QStringLiteral("Internationalization_") +
                                ConfigHandler().uiLanguage(),
                              path);
        }
        if (foundTranslation) {
            break;
        }
    }
    if (!foundTranslation) {
        if (ConfigHandler().uiLanguage() == QStringLiteral("auto")) {
            QLocale l;
            qWarning() << QStringLiteral(
                            "No WoodyShot translation found for %1")
                            .arg(l.uiLanguages().join(", "));
        } else {
            qWarning() << QStringLiteral(
                            "No WoodyShot translation found for %1")
                            .arg(ConfigHandler().uiLanguage());
        }
    }

    foundTranslation = false;
    for (const QString& path : PathInfo::translationsPaths()) {
        if (ConfigHandler().uiLanguage() == QStringLiteral("auto")) {
            foundTranslation = qtTranslator.load(
              QLocale::system(), QStringLiteral("qt"), QStringLiteral("_"),
              path);
        } else {
            foundTranslation = qtTranslator.load(
              QStringLiteral("qt_") + ConfigHandler().uiLanguage(), path);
        }
        if (foundTranslation) {
            break;
        }
    }
    if (!foundTranslation) {
        if (ConfigHandler().uiLanguage() == QStringLiteral("auto")) {
            foundTranslation = qtTranslator.load(
              QLocale::system(), QStringLiteral("qt"), QStringLiteral("_"),
              QLibraryInfo::path(QLibraryInfo::TranslationsPath));
        } else {
            foundTranslation = qtTranslator.load(
              QStringLiteral("qt_") + ConfigHandler().uiLanguage(),
              QLibraryInfo::path(QLibraryInfo::TranslationsPath));
        }
    }
    if (!foundTranslation) {
        if (ConfigHandler().uiLanguage() == QStringLiteral("auto")) {
            qWarning() << QStringLiteral("No Qt translation found for %1")
                            .arg(QLocale::languageToString(
                              QLocale::system().language()));
        } else {
            qWarning() << QStringLiteral("No Qt translation found for %1")
                            .arg(ConfigHandler().uiLanguage());
        }
    }

    qApp->installTranslator(&translator);
    qApp->installTranslator(&qtTranslator);
}

void configureApp(bool gui, QTranslator& translator, QTranslator& qtTranslator)
{
    if (gui) {
        QGuiApplication::setDesktopFileName(
          QStringLiteral("org.woodyshot.Woodyshot"));
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        QApplication::setStyle("Fusion"); // Supports dark scheme on Win 10/11
#else
        QApplication::setStyle(new StyleOverride);
#endif
    }

    auto app = QCoreApplication::instance();
    app->setAttribute(Qt::AA_DontCreateNativeWidgetSiblings, true);
    configureTranslation(translator, qtTranslator);
}

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
void registerPortalAppId()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }

    QDBusMessage call = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.portal.Desktop"),
      QStringLiteral("/org/freedesktop/portal/desktop"),
      QStringLiteral("org.freedesktop.host.portal.Registry"),
      QStringLiteral("Register"));
    call << QStringLiteral("org.woodyshot.Woodyshot") << QVariantMap();

    const QDBusMessage reply = bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning() << "Failed to register the portal application id:"
                   << reply.errorMessage();
    }
}
#endif

// TODO find a way so we don't have to do this
/// Recreate the application as a QApplication
void reinitializeAsQApplication(int& argc,
                                char* argv[],
                                QTranslator& translator,
                                QTranslator& qtTranslator)
{
    delete QCoreApplication::instance();
    new QApplication(argc, argv);
    configureApp(true, translator, qtTranslator);
}

int main(int argc, char* argv[])
{

    QTranslator translator, qtTranslator;

    // Required for saving button list QList<CaptureTool::Type>
    qRegisterMetaType<QList<int>>();

    QCoreApplication::setApplicationVersion(APP_VERSION);
    QCoreApplication::setApplicationName(QStringLiteral("woodyshot"));
    QCoreApplication::setOrganizationName(QStringLiteral("woodyshot"));

    // no arguments, just launch Flameshot
    if (argc == 1) {
#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
        registerPortalAppId();
#endif
        QApplication app(argc, argv);
        configureTranslation(translator, qtTranslator);

        auto* daemonMutex = daemonMutexLock();
        if (!daemonMutex) {
            return 0;
        }
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [daemonMutex]() {
            daemonMutex->detach();
            delete daemonMutex;
        });

        configureApp(true, translator, qtTranslator);
        auto c = Flameshot::instance();
        FlameshotDaemon::start();

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
        new FlameshotDBusAdapter(c);
        QDBusConnection dbus = QDBusConnection::sessionBus();
        if (!dbus.isConnected()) {
            AbstractLogger::error()
              << QObject::tr("Unable to connect via DBus");
        }
        dbus.registerObject(QStringLiteral("/"), c);
        dbus.registerService(QStringLiteral("org.woodyshot.Woodyshot"));
#endif
        return qApp->exec();
    }

    /*--------------|
     * CLI parsing  |
     * ------------*/
    new QCoreApplication(argc, argv);
    configureApp(false, translator, qtTranslator);

    CommandLineParser parser;
    // Add description
    parser.setDescription(
      QObject::tr("Powerful yet simple to use screenshot software."));
    parser.setGeneralErrorMessage(QObject::tr("See") + " woodyshot --help.");
    // Arguments
    CommandArgument fullArgument(
      QStringLiteral("full"),
      QObject::tr("Capture screenshot of all monitors at the same time."));
    CommandArgument guiArgument(
      QStringLiteral("gui"),
      QObject::tr("Start a manual capture in GUI mode."));
    CommandArgument configArgument(QStringLiteral("config"),
                                   QObject::tr("Configure") + " woodyshot.");
    CommandArgument screenArgument(
      QStringLiteral("screen"),
      QObject::tr("Capture a screenshot of the specified monitor."));
    CommandArgument installArgument(
      QStringLiteral("install"),
      QObject::tr("Install a desktop integration."));
    CommandArgument systemdArgument(
      QStringLiteral("systemd"),
      QObject::tr("Install and start the systemd service."));
    CommandArgument shortcutsArgument(
      QStringLiteral("shortcuts"),
      QObject::tr("Check or apply the global screenshot shortcuts."));

    // Options
    CommandOption pathOption(
      { "p", "path" },
      QObject::tr("Existing directory or new file to save to"),
      QStringLiteral("path"));
    CommandOption clipboardOption(
      { "c", "clipboard" }, QObject::tr("Save the capture to the clipboard"));
    CommandOption pinOption("pin",
                            QObject::tr("Pin the capture to the screen"));
    CommandOption delayOption({ "d", "delay" },
                              QObject::tr("Delay time in milliseconds"),
                              QStringLiteral("milliseconds"));

    CommandOption useLastRegionOption(
      "last-region",
      QObject::tr("Repeat screenshot with previously selected region"));

    CommandOption regionOption("region",
                               QObject::tr("Screenshot region to select"),
                               QStringLiteral("WxH+X+Y or string"));
    CommandOption filenameOption({ "f", "filename" },
                                 QObject::tr("Set the filename pattern"),
                                 QStringLiteral("pattern"));
    CommandOption acceptOnSelectOption(
      { "s", "accept-on-select" },
      QObject::tr("Accept capture as soon as a selection is made"));
    CommandOption trayOption({ "t", "trayicon" },
                             QObject::tr("Enable or disable the trayicon"),
                             QStringLiteral("bool"));
    CommandOption autostartOption(
      { "a", "autostart" },
      QObject::tr("Enable or disable run at startup"),
      QStringLiteral("bool"));
    CommandOption notificationOption(
      { "n", "notifications" },
      QObject::tr("Enable or disable the notifications"),
      QStringLiteral("bool"));
    CommandOption checkOption(
      "check", QObject::tr("Check the configuration for errors"));
    CommandOption showHelpOption(
      { "s", "showhelp" },
      QObject::tr("Show the help message in the capture mode"),
      QStringLiteral("bool"));
    CommandOption mainColorOption({ "m", "maincolor" },
                                  QObject::tr("Define the main UI color"),
                                  QStringLiteral("color-code"));
    CommandOption contrastColorOption(
      { "k", "contrastcolor" },
      QObject::tr("Define the contrast UI color"),
      QStringLiteral("color-code"));
    CommandOption rawImageOption({ "r", "raw" },
                                 QObject::tr("Print raw PNG capture"));
    CommandOption selectionOption(
      { "g", "print-geometry" },
      QObject::tr("Print geometry of the selection in the format WxH+X+Y. Does "
                  "nothing if raw is specified"));
    CommandOption screenNumberOption(
      { "n", "number" },
      QObject::tr("Define the screen to capture (starting from 0)") + ",\n" +
        QObject::tr("default: screen containing the cursor"),
      QObject::tr("Screen number"),
      QStringLiteral("-1"));
    CommandOption editOption(
      { "e", "edit" },
      QObject::tr("Interactively select and edit the screenshot region"));
    CommandOption systemdUninstallOption(
      "uninstall",
      QObject::tr("Stop and remove the installed systemd service"));
    CommandOption systemdNoStartOption(
      "no-start",
      QObject::tr("Write the files without enabling or starting the service"));
    CommandOption systemdSystemOption(
      "system",
      QObject::tr("Install a system-wide service for the given desktop user"),
      QStringLiteral("user"));
    CommandOption shortcutsCheckOption(
      "check",
      QObject::tr("Check the shortcut configuration and portal state"));
    CommandOption shortcutsApplyOption(
      "apply",
      QObject::tr("Re-submit the shortcut settings to the desktop portal"));
    CommandOption shortcutsScreenshotOption(
      "take-screenshot",
      QObject::tr("Set the shortcut that activates screenshot capture"),
      QStringLiteral("shortcut"));
    CommandOption shortcutsPinOption(
      "take-screenshot-pin",
      QObject::tr("Set the shortcut that captures and pins a screenshot"),
      QStringLiteral("shortcut"));

    // Add checkers
    auto colorChecker = [](const QString& colorCode) -> bool {
        QColor parsedColor(colorCode);
        return parsedColor.isValid() && parsedColor.alphaF() == 1.0;
    };
    QString colorErr =
      QObject::tr("Invalid color, "
                  "this flag supports the following formats:\n"
                  "- #RGB (each of R, G, and B is a single hex digit)\n"
                  "- #RRGGBB\n- #RRRGGGBBB\n"
                  "- #RRRRGGGGBBBB\n"
                  "- Named colors like 'blue' or 'red'\n"
                  "You may need to escape the '#' sign as in '\\#FFF'");

    const QString delayErr =
      QObject::tr("Invalid delay, it must be a number greater than 0");
    const QString numberErr =
      QObject::tr("Invalid screen number, it must be non negative");
    const QString regionErr = QObject::tr(
      "Invalid region, use 'WxH+X+Y' or 'all' or 'screen0/screen1/...'.");
    auto numericChecker = [](const QString& delayValue) -> bool {
        bool ok;
        int value = delayValue.toInt(&ok);
        return ok && value >= 0;
    };
    auto regionChecker = [](const QString& region) -> bool {
        Region valueHandler;
        return valueHandler.check(region);
    };

    const QString pathErr =
      QObject::tr("Invalid path, must be an existing directory or a new file "
                  "in an existing directory");
    auto pathChecker = [pathErr](const QString& pathValue) -> bool {
        QFileInfo fileInfo(pathValue);
        if (fileInfo.isDir() || fileInfo.dir().exists()) {
            return true;
        } else {
            AbstractLogger::error() << QObject::tr(pathErr.toLatin1().data());
            return false;
        }
    };

    const QString booleanErr =
      QObject::tr("Invalid value, it must be defined as 'true' or 'false'");
    auto booleanChecker = [](const QString& value) -> bool {
        return value == QLatin1String("true") ||
               value == QLatin1String("false");
    };

    contrastColorOption.addChecker(colorChecker, colorErr);
    mainColorOption.addChecker(colorChecker, colorErr);
    delayOption.addChecker(numericChecker, delayErr);
    regionOption.addChecker(regionChecker, regionErr);
    useLastRegionOption.addChecker(booleanChecker, booleanErr);
    pathOption.addChecker(pathChecker, pathErr);
    trayOption.addChecker(booleanChecker, booleanErr);
    autostartOption.addChecker(booleanChecker, booleanErr);
    notificationOption.addChecker(booleanChecker, booleanErr);
    showHelpOption.addChecker(booleanChecker, booleanErr);
    screenNumberOption.addChecker(numericChecker, numberErr);

    // Relationships
    parser.AddArgument(guiArgument);
    parser.AddArgument(screenArgument);
    parser.AddArgument(fullArgument);
    parser.AddArgument(configArgument);
    parser.AddArgument(installArgument);
    parser.AddArgument(systemdArgument, installArgument);
    parser.AddArgument(shortcutsArgument);
    auto helpOption = parser.addHelpOption();
    auto versionOption = parser.addVersionOption();
    parser.AddOptions({ pathOption,
                        clipboardOption,
                        delayOption,
                        regionOption,
                        useLastRegionOption,
                        rawImageOption,
                        selectionOption,
                        pinOption,
                        acceptOnSelectOption },
                      guiArgument);
    parser.AddOptions({ screenNumberOption,
                        editOption,
                        clipboardOption,
                        pathOption,
                        delayOption,
                        regionOption,
                        rawImageOption,
                        pinOption },
                      screenArgument);
    parser.AddOptions(
      { pathOption, clipboardOption, delayOption, rawImageOption },
      fullArgument);
    parser.AddOptions({ autostartOption,
                        notificationOption,
                        filenameOption,
                        trayOption,
                        showHelpOption,
                        mainColorOption,
                        contrastColorOption,
                        checkOption },
                      configArgument);
    parser.AddOptions({ systemdUninstallOption,
                        systemdNoStartOption,
                        systemdSystemOption },
                      systemdArgument);
    parser.AddOptions({ shortcutsCheckOption,
                        shortcutsApplyOption,
                        shortcutsScreenshotOption,
                        shortcutsPinOption },
                      shortcutsArgument);
    // Parse
    if (!parser.parse(qApp->arguments())) {
        goto finish;
    }

    // PROCESS DATA
    //--------------
    Flameshot::setOrigin(Flameshot::CLI);
    if (parser.isSet(helpOption) || parser.isSet(versionOption)) {
    } else if (parser.isSet(guiArgument)) { // GUI
        reinitializeAsQApplication(argc, argv, translator, qtTranslator);

        // Prevent multiple instances of 'flameshot gui' from running if not
        // configured to do so.
        if (!ConfigHandler().allowMultipleGuiInstances()) {
            auto* mutex = guiMutexLock();
            if (!mutex) {
                return 1;
            }
            QObject::connect(
              qApp, &QCoreApplication::aboutToQuit, qApp, [mutex]() {
                  mutex->detach();
                  delete mutex;
              });
        }

        // Option values
        QString path = parser.value(pathOption);
        if (!path.isEmpty()) {
            path = QDir(path).absolutePath();
        }
        int delay = parser.value(delayOption).toInt();
        QString region = parser.value(regionOption);
        bool useLastRegion = parser.isSet(useLastRegionOption);
        bool clipboard = parser.isSet(clipboardOption);
        bool raw = parser.isSet(rawImageOption);
        bool printGeometry = parser.isSet(selectionOption);
        bool pin = parser.isSet(pinOption);
        bool acceptOnSelect = parser.isSet(acceptOnSelectOption);
        CaptureRequest req(CaptureRequest::GRAPHICAL_MODE, delay, path);
        if (!region.isEmpty()) {
            auto selectionRegion = Region().value(region).toRect();
            req.setInitialSelection(selectionRegion);
        } else if (useLastRegion) {
            req.setInitialSelection(getLastRegion());
        }
        if (clipboard) {
            req.addTask(CaptureRequest::COPY);
        }
        if (raw) {
            req.addTask(CaptureRequest::PRINT_RAW);
        }
        if (!path.isEmpty()) {
            req.addSaveTask(path);
        }
        if (printGeometry) {
            req.addTask(CaptureRequest::PRINT_GEOMETRY);
        }
        if (pin) {
            req.addTask(CaptureRequest::PIN);
            req.addTask(CaptureRequest::PIN_ON_SELECT);
        }
        if (acceptOnSelect) {
            req.addTask(CaptureRequest::ACCEPT_ON_SELECT);
            if (!clipboard && !raw && path.isEmpty() && !printGeometry &&
                !pin) {
                req.addSaveTask();
            }
        }
        int guiExitCode = requestCaptureAndWait(req);
        delete qApp;
        return guiExitCode;
    } else if (parser.isSet(fullArgument)) { // FULL
        reinitializeAsQApplication(argc, argv, translator, qtTranslator);

        // Option values
        QString path = parser.value(pathOption);
        if (!path.isEmpty()) {
            path = QDir(path).absolutePath();
        }
        int delay = parser.value(delayOption).toInt();
        bool clipboard = parser.isSet(clipboardOption);
        bool raw = parser.isSet(rawImageOption);

        CaptureRequest req(CaptureRequest::FULLSCREEN_MODE, delay);
        if (clipboard) {
            req.addTask(CaptureRequest::COPY);
        }
        if (!path.isEmpty()) {
            req.addSaveTask(path);
        }
        if (raw) {
            req.addTask(CaptureRequest::PRINT_RAW);
        }
        if (!clipboard && path.isEmpty() && !raw) {
            req.addSaveTask();
        }
        {
            int fullExitCode = requestCaptureAndWait(req);
            delete qApp;
            return fullExitCode;
        }
    } else if (parser.isSet(screenArgument)) { // SCREEN
        reinitializeAsQApplication(argc, argv, translator, qtTranslator);

        QString numberStr = parser.value(screenNumberOption);
        // Option values
        int screenNumber =
          numberStr.startsWith(QLatin1String("-")) ? -1 : numberStr.toInt();
        QString path = parser.value(pathOption);
        if (!path.isEmpty()) {
            path = QDir(path).absolutePath();
        }
        int delay = parser.value(delayOption).toInt();
        QString region = parser.value(regionOption);
        bool clipboard = parser.isSet(clipboardOption);
        bool raw = parser.isSet(rawImageOption);
        bool pin = parser.isSet(pinOption);
        bool edit = parser.isSet(editOption);

        CaptureRequest req(CaptureRequest::SCREEN_MODE, delay, screenNumber);
        if (edit) {
            req = CaptureRequest(CaptureRequest::GRAPHICAL_MODE, delay);
            if (screenNumber >= 0) {
                req.setSelectedMonitor(screenNumber);
            }
        }

        if (!region.isEmpty()) {
            if (region.startsWith("screen")) {
                AbstractLogger::error()
                  << "The 'screen' command does not support "
                     "'--region screen<N>'.\n"
                     "See woodyshot --help.\n";
                exit(1);
            }
            req.setInitialSelection(Region().value(region).toRect());
        }
        if (clipboard) {
            req.addTask(CaptureRequest::COPY);
        }
        if (raw) {
            req.addTask(CaptureRequest::PRINT_RAW);
        }
        if (!path.isEmpty()) {
            req.addSaveTask(path);
        }
        if (pin) {
            req.addTask(CaptureRequest::PIN);
        }

        if (!edit && !clipboard && !raw && path.isEmpty() && !pin) {
            req.addSaveTask();
        }

        {
            int screenExitCode = requestCaptureAndWait(req);
            delete qApp;
            return screenExitCode;
        }
    } else if (parser.isSet(installArgument)) {
        if (!parser.isSet(systemdArgument)) {
            AbstractLogger::error()
              << QObject::tr("Missing install target. Use 'woodyshot install "
                             "systemd'.");
            delete qApp;
            return 1;
        }
        const bool uninstall = parser.isSet(systemdUninstallOption);
        const bool start = !parser.isSet(systemdNoStartOption);
        const QString systemUser = parser.value(systemdSystemOption);
        const int installExitCode =
          SystemdInstaller::run(start, uninstall, systemUser);
        delete qApp;
        return installExitCode;
    } else if (parser.isSet(shortcutsArgument)) { // SHORTCUTS
        const QString screenshotShortcut =
          parser.value(shortcutsScreenshotOption);
        const QString pinShortcut = parser.value(shortcutsPinOption);
        const bool check = parser.isSet(shortcutsCheckOption) ||
                           (!parser.isSet(shortcutsApplyOption) &&
                            screenshotShortcut.isEmpty() &&
                            pinShortcut.isEmpty());
        const bool apply = parser.isSet(shortcutsApplyOption);

        ConfigHandler config;
        if (!screenshotShortcut.isEmpty() &&
            !config.setShortcut(QStringLiteral("TAKE_SCREENSHOT"),
                                screenshotShortcut)) {
            AbstractLogger::error()
              << QObject::tr("Invalid screenshot shortcut: %1")
                   .arg(screenshotShortcut);
            delete qApp;
            return 1;
        }
        if (!pinShortcut.isEmpty() &&
            !config.setShortcut(QStringLiteral("TAKE_SCREENSHOT_PIN"),
                                pinShortcut)) {
            AbstractLogger::error()
              << QObject::tr("Invalid screenshot-and-pin shortcut: %1")
                   .arg(pinShortcut);
            delete qApp;
            return 1;
        }

        if (check) {
            QTextStream(stdout)
              << QObject::tr("Take screenshot: %1")
                   .arg(config.shortcut(QStringLiteral("TAKE_SCREENSHOT")))
              << '\n'
              << QObject::tr("Take screenshot and pin: %1")
                   .arg(config.shortcut(
                     QStringLiteral("TAKE_SCREENSHOT_PIN")))
              << '\n';
#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
            QDBusMessage statusCall = QDBusMessage::createMethodCall(
              QStringLiteral("org.woodyshot.Woodyshot"),
              QStringLiteral("/"),
              QStringLiteral("org.woodyshot.Woodyshot"),
              QStringLiteral("shortcutsStatus"));
            const QDBusMessage statusReply =
              QDBusConnection::sessionBus().call(statusCall, QDBus::Block, 6000);
            if (statusReply.type() == QDBusMessage::ErrorMessage) {
                AbstractLogger::error()
                  << QObject::tr("WoodyShot daemon is not reachable: %1")
                       .arg(statusReply.errorMessage());
                delete qApp;
                return 1;
            }
            if (!statusReply.arguments().isEmpty()) {
                QTextStream(stdout)
                  << statusReply.arguments().constFirst().toString() << '\n';
            }
#else
            QTextStream(stdout)
              << QObject::tr("The desktop portal is only used on Linux.")
              << '\n';
#endif
        }

        if (apply) {
#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
            QDBusMessage applyCall = QDBusMessage::createMethodCall(
              QStringLiteral("org.woodyshot.Woodyshot"),
              QStringLiteral("/"),
              QStringLiteral("org.woodyshot.Woodyshot"),
              QStringLiteral("applyShortcuts"));
            const QDBusMessage applyReply =
              QDBusConnection::sessionBus().call(applyCall, QDBus::Block, 2000);
            if (applyReply.type() == QDBusMessage::ErrorMessage) {
                AbstractLogger::error()
                  << QObject::tr("WoodyShot daemon is not reachable: %1")
                       .arg(applyReply.errorMessage());
                delete qApp;
                return 1;
            }
            QTextStream(stdout)
              << QObject::tr("Shortcut settings submitted to the desktop "
                             "portal. Run 'woodyshot shortcuts --check' to "
                             "verify the result.")
              << '\n';
#else
            AbstractLogger::error()
              << QObject::tr("Submitting shortcuts through the desktop portal "
                             "is only supported on Linux.");
            delete qApp;
            return 1;
#endif
        }
    } else if (parser.isSet(configArgument)) { // CONFIG
        bool autostart = parser.isSet(autostartOption);
        bool notification = parser.isSet(notificationOption);
        bool filename = parser.isSet(filenameOption);
        bool tray = parser.isSet(trayOption);
        bool mainColor = parser.isSet(mainColorOption);
        bool contrastColor = parser.isSet(contrastColorOption);
        bool check = parser.isSet(checkOption);
        bool someFlagSet = (autostart || notification || filename || tray ||
                            mainColor || contrastColor || check);
        if (check) {
            AbstractLogger err = AbstractLogger::error(AbstractLogger::Stderr);
            bool ok = ConfigHandler().checkForErrors(&err);
            if (ok) {
                AbstractLogger::info()
                  << QStringLiteral("No errors detected.\n");
                goto finish;
            } else {
                return 1;
            }
        }
        if (!someFlagSet) {
            AbstractLogger::info()
              << QStringLiteral(
                   "Configuration is stored in woodyshot.ini. Use --autostart, "
                   "--filename, --trayicon, --notifications, --maincolor or "
                   "--contrastcolor to change it.\n");
        } else {
            ConfigHandler config;

            if (autostart) {
                config.setStartupLaunch(parser.value(autostartOption) ==
                                        "true");
            }
            if (notification) {
                config.setShowDesktopNotification(
                  parser.value(notificationOption) == "true");
            }
            if (filename) {
                QString newFilename(parser.value(filenameOption));
                config.setFilenamePattern(newFilename);
                FileNameHandler fh;
                QTextStream(stdout)
                  << QStringLiteral("The new pattern is '%1'\n"
                                    "Parsed pattern example: %2\n")
                       .arg(newFilename, fh.parsedPattern());
            }
            if (tray) {
                config.setDisabledTrayIcon(parser.value(trayOption) == "false");
            }
            if (mainColor) {
                // TODO use value handler
                QString colorCode = parser.value(mainColorOption);
                QColor parsedColor(colorCode);
                config.setUiColor(parsedColor);
            }
            if (contrastColor) {
                QString colorCode = parser.value(contrastColorOption);
                QColor parsedColor(colorCode);
                config.setContrastUiColor(parsedColor);
            }
        }
    }
finish:
    delete qApp;
    return 0;
}
