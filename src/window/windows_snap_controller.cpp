#include "windows_snap_controller.h"

#include <QApplication>
#include <QMainWindow>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

WindowsSnapController::WindowsSnapController(QMainWindow *window, QObject *parent)
    : QObject(parent)
    , window_(window)
{
    qApp->installNativeEventFilter(this);
}

WindowsSnapController::~WindowsSnapController()
{
    if (qApp != nullptr) {
        qApp->removeNativeEventFilter(this);
    }
}

void WindowsSnapController::applyWindowStyle()
{
    if (window_ == nullptr) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window_->winId());
    nativeWindow_ = reinterpret_cast<quintptr>(hwnd);
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const LONG_PTR snapStyle = style | WS_THICKFRAME | WS_MAXIMIZEBOX;
    if (snapStyle == style) {
        return;
    }

    SetWindowLongPtrW(hwnd, GWL_STYLE, snapStyle);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

bool WindowsSnapController::nativeEventFilter(const QByteArray &eventType, void *message,
                                              qintptr *result)
{
    if ((eventType != QByteArrayLiteral("windows_generic_MSG") &&
         eventType != QByteArrayLiteral("windows_dispatcher_MSG")) ||
        message == nullptr || result == nullptr) {
        return false;
    }

    const auto *msg = static_cast<const MSG *>(message);
    if (reinterpret_cast<quintptr>(msg->hwnd) != nativeWindow_) {
        return false;
    }

    if (msg->message == WM_NCCALCSIZE) {
        // Keep the added sizing frame available to the Windows shell without
        // reserving native non-client pixels around the custom Qt chrome.
        *result = 0;
        return true;
    }
    return false;
}
