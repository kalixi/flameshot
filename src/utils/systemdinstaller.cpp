// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "systemdinstaller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>

#if defined(Q_OS_LINUX)
#include <unistd.h>
#endif

namespace {

int fail(const QString& message)
{
    QTextStream(stderr) << message << '\n';
    return 1;
}

void info(const QString& message)
{
    QTextStream(stdout) << message << '\n';
}

#if defined(Q_OS_LINUX)

QString sourceExecutable()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty()) {
        return QFileInfo(appImage).absoluteFilePath();
    }
    return QFileInfo(QCoreApplication::applicationFilePath())
      .absoluteFilePath();
}

QString userTarget()
{
    return QDir::home().filePath(QStringLiteral(".local/bin/woodyshot"));
}

QString userUnitDir()
{
    QString configHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (configHome.isEmpty()) {
        configHome = QDir::home().filePath(QStringLiteral(".config"));
    }
    return QDir(configHome).filePath(QStringLiteral("systemd/user"));
}

QString userUnit()
{
    return QDir(userUnitDir()).filePath(QStringLiteral("woodyshot.service"));
}

QString userDesktop()
{
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty()) {
        dataHome = QDir::home().filePath(QStringLiteral(".local/share"));
    }
    return QDir(dataHome).filePath(
      QStringLiteral("applications/org.woodyshot.Woodyshot.desktop"));
}

QString systemDesktop()
{
    return QStringLiteral(
      "/usr/share/applications/org.woodyshot.Woodyshot.desktop");
}

QString desktopContents(const QString& executablePath)
{
    return QStringLiteral(
             "[Desktop Entry]\n"
             "Name=Woodyshot\n"
             "Comment=Powerful yet simple to use screenshot software.\n"
             "Exec=%1\n"
             "Icon=org.woodyshot.Woodyshot\n"
             "Terminal=false\n"
             "Type=Application\n"
             "Categories=Graphics;\n"
             "StartupNotify=false\n"
             "Actions=Capture;\n"
             "X-DBUS-ServiceName=org.woodyshot.Woodyshot\n"
             "\n"
             "[Desktop Action Capture]\n"
             "Name=Take screenshot\n"
             "Exec=%1 gui\n")
      .arg(executablePath);
}

QString userUnitContents()
{
    return QStringLiteral(
             "[Unit]\n"
             "Description=Woodyshot screenshot daemon\n"
             "After=graphical-session.target\n"
             "PartOf=graphical-session.target\n"
             "\n"
             "[Service]\n"
             "Type=simple\n"
             "ExecStart=%h/.local/bin/woodyshot\n"
             "Restart=on-failure\n"
             "RestartSec=2\n"
             "\n"
             "[Install]\n"
             "WantedBy=graphical-session.target\n");
}

QString systemUnitContents()
{
    return QStringLiteral(
             "[Unit]\n"
             "Description=Woodyshot screenshot daemon for %i\n"
             "After=graphical.target\n"
             "Wants=graphical.target\n"
             "\n"
             "[Service]\n"
             "Type=simple\n"
             "User=%i\n"
             "Environment=DISPLAY=:0\n"
             "EnvironmentFile=-/etc/default/woodyshot\n"
             "ExecStart=/bin/sh -c 'export XDG_RUNTIME_DIR=/run/user/$(id -u); "
             "exec /usr/local/bin/woodyshot'\n"
             "Restart=on-failure\n"
             "RestartSec=5\n"
             "\n"
             "[Install]\n"
             "WantedBy=graphical.target\n");
}

bool writeFile(const QString& path,
               const QByteArray& data,
               QFileDevice::Permissions permissions)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (file.write(data) != data.size()) {
        return false;
    }
    file.close();
    return file.setPermissions(permissions);
}

bool installBinary(const QString& target, QString* error)
{
    const QString source = sourceExecutable();
    const QFileInfo sourceInfo(source);
    const QFileInfo targetInfo(target);
    if (!sourceInfo.isFile()) {
        *error = QObject::tr("Cannot find the running executable: %1")
                   .arg(source);
        return false;
    }
    if (sourceInfo.canonicalFilePath() == targetInfo.canonicalFilePath()) {
        return true;
    }

    QDir().mkpath(targetInfo.absolutePath());
    if (targetInfo.exists() && !QFile::remove(target)) {
        *error =
          QObject::tr("Cannot replace the installed binary: %1").arg(target);
        return false;
    }
    if (!QFile::copy(source, target)) {
        *error = QObject::tr("Cannot copy %1 to %2").arg(source, target);
        return false;
    }
    if (!QFile::setPermissions(target,
                               QFileDevice::ReadOwner |
                                 QFileDevice::WriteOwner |
                                 QFileDevice::ExeOwner | QFileDevice::ReadGroup |
                                 QFileDevice::ExeGroup |
                                 QFileDevice::ReadOther |
                                 QFileDevice::ExeOther)) {
        *error = QObject::tr("Cannot make %1 executable").arg(target);
        return false;
    }
    return true;
}

bool runSystemctl(const QStringList& arguments, QString* error)
{
    error->clear();
    QProcess process;
    process.start(QStringLiteral("systemctl"), arguments);
    if (!process.waitForStarted()) {
        *error = QObject::tr("Cannot run systemctl");
        return false;
    }
    if (!process.waitForFinished(30000)) {
        process.kill();
        *error = QObject::tr("systemctl did not finish");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0) {
        *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        if (error->isEmpty()) {
            *error = QObject::tr("systemctl failed");
        }
        return false;
    }
    return true;
}

bool validDesktopUser(const QString& user)
{
    static const QRegularExpression validName(
      QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
    if (user.isEmpty() || user == QStringLiteral("root") ||
        !validName.match(user).hasMatch()) {
        return false;
    }
    QProcess process;
    process.start(QStringLiteral("id"),
                  { QStringLiteral("-u"), QStringLiteral("--"), user });
    return process.waitForFinished(5000) &&
           process.exitStatus() == QProcess::NormalExit &&
           process.exitCode() == 0;
}

int installUserService(bool start)
{
    if (geteuid() == 0) {
        return fail(QObject::tr(
          "Do not run the user service installer as root; use --system USER "
          "for a system-wide service."));
    }

    const QString target = userTarget();
    QString error;
    if (!installBinary(target, &error)) {
        return fail(error);
    }
    if (!writeFile(userUnit(),
                   userUnitContents().toUtf8(),
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                     QFileDevice::ReadGroup | QFileDevice::ReadOther)) {
        return fail(QObject::tr("Cannot write %1").arg(userUnit()));
    }
    if (!writeFile(userDesktop(),
                   desktopContents(target).toUtf8(),
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                     QFileDevice::ReadGroup | QFileDevice::ReadOther)) {
        return fail(QObject::tr("Cannot write %1").arg(userDesktop()));
    }
    info(QObject::tr("Installed %1").arg(target));
    info(QObject::tr("Installed %1").arg(userUnit()));
    info(QObject::tr("Installed %1").arg(userDesktop()));
    if (!start) {
        info(QObject::tr(
          "Service files written; run 'systemctl --user enable --now "
          "woodyshot.service' to start it."));
        return 0;
    }
    if (!runSystemctl({ QStringLiteral("--user"),
                        QStringLiteral("daemon-reload") },
                      &error) ||
        !runSystemctl({ QStringLiteral("--user"),
                        QStringLiteral("enable"),
                        QStringLiteral("--now"),
                        QStringLiteral("woodyshot.service") },
                      &error)) {
        return fail(error);
    }
    info(QObject::tr("Enabled and started woodyshot.service"));
    return 0;
}

int uninstallUserService()
{
    if (geteuid() == 0) {
        return fail(QObject::tr(
          "Do not run the user service installer as root; use --system USER "
          "for a system-wide service."));
    }
    QString error;
    runSystemctl({ QStringLiteral("--user"),
                   QStringLiteral("disable"),
                   QStringLiteral("--now"),
                   QStringLiteral("woodyshot.service") },
                 &error);
    if (!QFile::remove(userUnit()) && QFileInfo::exists(userUnit())) {
        return fail(QObject::tr("Cannot remove %1").arg(userUnit()));
    }
    if (!QFile::remove(userDesktop()) && QFileInfo::exists(userDesktop())) {
        return fail(QObject::tr("Cannot remove %1").arg(userDesktop()));
    }
    runSystemctl({ QStringLiteral("--user"),
                   QStringLiteral("daemon-reload") },
                 &error);
    info(QObject::tr("Removed %1").arg(userUnit()));
    info(QObject::tr("Removed %1").arg(userDesktop()));
    return 0;
}

int installSystemService(bool start, const QString& user)
{
    if (geteuid() != 0) {
        return fail(QObject::tr(
          "Run the system service installer as root (for example with "
          "sudo)."));
    }
    if (!validDesktopUser(user)) {
        return fail(QObject::tr("Invalid desktop user: %1").arg(user));
    }

    const QString target = QStringLiteral("/usr/local/bin/woodyshot");
    QString error;
    if (!installBinary(target, &error)) {
        return fail(error);
    }
    const QString unit = QStringLiteral("/etc/systemd/system/woodyshot@.service");
    if (!writeFile(unit,
                   systemUnitContents().toUtf8(),
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                     QFileDevice::ReadGroup | QFileDevice::ReadOther)) {
        return fail(QObject::tr("Cannot write %1").arg(unit));
    }
    if (!writeFile(systemDesktop(),
                   desktopContents(target).toUtf8(),
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                     QFileDevice::ReadGroup | QFileDevice::ReadOther)) {
        return fail(QObject::tr("Cannot write %1").arg(systemDesktop()));
    }
    info(QObject::tr("Installed %1").arg(target));
    info(QObject::tr("Installed %1").arg(unit));
    info(QObject::tr("Installed %1").arg(systemDesktop()));
    if (!start) {
        info(QObject::tr(
          "Service files written; run 'systemctl enable --now "
          "woodyshot@%1.service' to start it.")
               .arg(user));
        return 0;
    }
    if (!runSystemctl({ QStringLiteral("daemon-reload") }, &error) ||
        !runSystemctl({ QStringLiteral("enable"),
                        QStringLiteral("--now"),
                        QStringLiteral("woodyshot@%1.service").arg(user) },
                      &error)) {
        return fail(error);
    }
    info(QObject::tr("Enabled and started woodyshot@%1.service").arg(user));
    return 0;
}

int uninstallSystemService(const QString& user)
{
    QString error;
    if (validDesktopUser(user)) {
        runSystemctl({ QStringLiteral("disable"),
                       QStringLiteral("--now"),
                       QStringLiteral("woodyshot@%1.service").arg(user) },
                     &error);
    }
    const QString unit = QStringLiteral("/etc/systemd/system/woodyshot@.service");
    if (!QFile::remove(unit) && QFileInfo::exists(unit)) {
        return fail(QObject::tr("Cannot remove %1").arg(unit));
    }
    if (!QFile::remove(systemDesktop()) &&
        QFileInfo::exists(systemDesktop())) {
        return fail(QObject::tr("Cannot remove %1").arg(systemDesktop()));
    }
    runSystemctl({ QStringLiteral("daemon-reload") }, &error);
    info(QObject::tr("Removed %1").arg(unit));
    info(QObject::tr("Removed %1").arg(systemDesktop()));
    return 0;
}

#endif // Q_OS_LINUX

} // namespace

int SystemdInstaller::run(bool start, bool uninstall, const QString& systemUser)
{
#if defined(Q_OS_LINUX)
    if (uninstall) {
        return systemUser.isEmpty() ? uninstallUserService()
                                    : uninstallSystemService(systemUser);
    }
    if (systemUser.isEmpty()) {
        return installUserService(start);
    }
    return installSystemService(start, systemUser);
#else
    Q_UNUSED(start);
    Q_UNUSED(uninstall);
    Q_UNUSED(systemUser);
    return fail(QObject::tr("The systemd integration is only available on Linux."));
#endif
}
