// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QString>

namespace SystemdInstaller {

// Install or remove the systemd integration. When systemUser is empty, the
// per-user service is used; otherwise the system template is installed for
// that desktop user.
int run(bool start, bool uninstall, const QString& systemUser);

} // namespace SystemdInstaller
