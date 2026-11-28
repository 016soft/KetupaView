#include "preference_value_names.h"

namespace ketupaview {

QString boundaryName(NavigationBoundary boundary)
{
    return boundary == NavigationBoundary::Wrap ? QStringLiteral("wrap")
                                                 : QStringLiteral("stop");
}

NavigationBoundary readBoundary(const QSettings &settings, const QString &key,
                                NavigationBoundary fallback)
{
    const QString value = settings.value(key).toString().toLower();
    if (value == QStringLiteral("wrap")) {
        return NavigationBoundary::Wrap;
    }
    if (value == QStringLiteral("stop")) {
        return NavigationBoundary::Stop;
    }
    return fallback;
}

QString escapeBehaviorName(EscapeBehavior behavior)
{
    switch (behavior) {
    case EscapeBehavior::ExitFullscreen: return QStringLiteral("exit-fullscreen");
    case EscapeBehavior::CloseWindow: return QStringLiteral("close-window");
    case EscapeBehavior::DoNothing: return QStringLiteral("none");
    }
    return QStringLiteral("exit-fullscreen");
}

EscapeBehavior readEscapeBehavior(const QSettings &settings)
{
    const QString value = settings.value(generalSettingsKey(u"escapeBehavior")).toString();
    if (value == QStringLiteral("close-window")) {
        return EscapeBehavior::CloseWindow;
    }
    if (value == QStringLiteral("none")) {
        return EscapeBehavior::DoNothing;
    }
    return EscapeBehavior::ExitFullscreen;
}

QString filePickerName(FilePickerMode mode)
{
    switch (mode) {
    case FilePickerMode::Automatic: return QStringLiteral("automatic");
    case FilePickerMode::System: return QStringLiteral("system");
    case FilePickerMode::BuiltIn: return QStringLiteral("built-in");
    }
    return QStringLiteral("automatic");
}

FilePickerMode readFilePicker(const QSettings &settings)
{
    const QString value = settings.value(generalSettingsKey(u"filePicker")).toString();
    if (value == QStringLiteral("system")) {
        return FilePickerMode::System;
    }
    if (value == QStringLiteral("built-in")) {
        return FilePickerMode::BuiltIn;
    }
    return FilePickerMode::Automatic;
}

QString thumbnailCacheModeName(ThumbnailCacheMode mode)
{
    return mode == ThumbnailCacheMode::ClearOnClose ? QStringLiteral("clear-on-close")
                                                    : QStringLiteral("keep");
}

ThumbnailCacheMode readThumbnailCacheMode(const QSettings &settings)
{
    return settings.value(generalSettingsKey(u"thumbnailCache")).toString() ==
                   QStringLiteral("clear-on-close")
               ? ThumbnailCacheMode::ClearOnClose
               : ThumbnailCacheMode::KeepUntilLimit;
}

} // namespace ketupaview
