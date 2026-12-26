// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "pathinfo.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>

const QString PathInfo::whiteIconPath()
{
    return QStringLiteral(":/img/material/white/");
}

const QString PathInfo::blackIconPath()
{
    return QStringLiteral(":/img/material/black/");
}

QStringList PathInfo::translationsPaths()
{
    QString binaryPath =
      QFileInfo(qApp->applicationDirPath()).absoluteFilePath();
    QString trPath = QDir::toNativeSeparators(binaryPath + "/translations");
#if defined(Q_OS_UNIX)
    QStringList paths;
#if defined(Q_OS_MACOS)
    // Inside the app bundle: Contents/MacOS/../Resources/translations
    paths << QDir::cleanPath(binaryPath + "/../Resources/translations");
#else
    // AppImage mounts the AppDir at a temporary path and exports APPDIR.
    QString appDir = qEnvironmentVariable("APPDIR");
    if (!appDir.isEmpty()) {
        paths << appDir + "/usr/share/flameshot/translations";
    }
    paths << QDir::cleanPath(binaryPath + "/../share/flameshot/translations");
#endif
    paths << QStringLiteral(APP_PREFIX) + "/share/flameshot/translations"
          << trPath << QStringLiteral("/usr/share/flameshot/translations")
          << QStringLiteral("/usr/local/share/flameshot/translations");
    return paths;
#endif
    return QStringList() << trPath;
}
