#pragma once

#include "preferences/os_integration_page.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QThread>

#include <algorithm>

namespace preferences_test {

// OsIntegrationPage reads the OS state on a worker thread. Tests that look at
// its rows, or compare dialog geometry, wait for that read to finish first.
inline bool waitForOsIntegrationIdle(const QObject &root, int timeoutMs = 15000)
{
    const QDeadlineTimer deadline(timeoutMs);
    const auto busy = [&root] {
        auto pages = root.findChildren<OsIntegrationPage *>();
        if (auto *page = qobject_cast<OsIntegrationPage *>(const_cast<QObject *>(&root))) {
            pages.append(page);
        }
        return std::any_of(pages.cbegin(), pages.cend(),
                           [](const OsIntegrationPage *page) { return page->isBusy(); });
    };
    while (busy()) {
        if (deadline.hasExpired()) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
    QCoreApplication::processEvents();
    return true;
}

} // namespace preferences_test
