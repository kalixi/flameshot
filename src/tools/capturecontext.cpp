// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturecontext.h"

// TODO rename
QPixmap CaptureContext::selectedScreenshotArea() const
{
    if (selection.isNull()) {
        return screenshot;
    } else {
        const qreal dpr = screenshot.devicePixelRatio();
        QRect physical(qRound(selection.x() * dpr),
                       qRound(selection.y() * dpr),
                       qRound(selection.width() * dpr),
                       qRound(selection.height() * dpr));
        return screenshot.copy(physical);
    }
}
