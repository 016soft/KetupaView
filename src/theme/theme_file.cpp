#include "theme_file.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace ketupaview::ui::themes {
namespace {

// --- Value formats --------------------------------------------------------

std::optional<int> parseInteger(const QString &value, int minimum, int maximum)
{
    bool ok = false;
    const int number = value.toInt(&ok);
    if (!ok || number < minimum || number > maximum) {
        return std::nullopt;
    }
    return number;
}

std::optional<int> parseRadius(const QString &value)
{
    if (value.compare(QLatin1String("round"), Qt::CaseInsensitive) == 0) {
        return RoundRadius;
    }
    return parseInteger(value, 0, 500);
}

std::optional<bool> parseBoolean(const QString &value)
{
    const QString lower = value.toLower();
    if (lower == u"yes" || lower == u"true" || lower == u"on" || lower == u"1") {
        return true;
    }
    if (lower == u"no" || lower == u"false" || lower == u"off" || lower == u"0") {
        return false;
    }
    return std::nullopt;
}

// rgb(r, g, b), rgba(r, g, b, a) with 0-255 channels (alpha also as a
// percentage), or anything QColor accepts: #rgb, #rrggbb, #aarrggbb, names.
std::optional<QColor> parseColor(const QString &value)
{
    static const QRegularExpression function(
        QStringLiteral(R"(^rgba?\(\s*([^)]*)\)$)"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = function.match(value);
    if (match.hasMatch()) {
        const QStringList parts = match.captured(1).split(QLatin1Char(','));
        if (parts.size() != 3 && parts.size() != 4) {
            return std::nullopt;
        }
        int channels[4] = {0, 0, 0, 255};
        for (qsizetype index = 0; index < parts.size(); ++index) {
            QString part = parts.at(index).trimmed();
            const bool percent = index == 3 && part.endsWith(QLatin1Char('%'));
            if (percent) {
                part.chop(1);
            }
            const std::optional<int> channel = parseInteger(part, 0, percent ? 100 : 255);
            if (!channel) {
                return std::nullopt;
            }
            channels[index] = percent ? (*channel * 255 + 50) / 100 : *channel;
        }
        return QColor(channels[0], channels[1], channels[2], channels[3]);
    }
    const QColor color = QColor::fromString(value);
    return color.isValid() ? std::optional<QColor>(color) : std::nullopt;
}

// "auto" leaves the color to the Dark/Light appearance.
std::optional<std::optional<QColor>> parseColorOrAuto(const QString &value)
{
    if (value.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0) {
        return std::optional<QColor>();
    }
    const std::optional<QColor> color = parseColor(value);
    if (!color) {
        return std::nullopt;
    }
    return std::optional<QColor>(*color);
}

QString formatColor(const QColor &color)
{
    if (color.alpha() == 255) {
        return color.name(QColor::HexRgb);
    }
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString formatColorOrAuto(const std::optional<QColor> &color)
{
    return color ? formatColor(*color) : QStringLiteral("auto");
}

QString formatRadius(int radius)
{
    return radius == RoundRadius ? QStringLiteral("round") : QString::number(radius);
}

QString formatBoolean(bool value)
{
    return value ? QStringLiteral("yes") : QStringLiteral("no");
}

constexpr std::pair<PanelPosition, const char *> PanelPositionNames[] = {
    {PanelPosition::BottomCenter, "bottom-center"}, {PanelPosition::BottomLeft, "bottom-left"},
    {PanelPosition::BottomRight, "bottom-right"},   {PanelPosition::TopCenter, "top-center"},
    {PanelPosition::TopLeft, "top-left"},           {PanelPosition::TopRight, "top-right"},
};

constexpr std::pair<NotificationPosition, const char *> NotificationPositionNames[] = {
    {NotificationPosition::TopLeft, "top-left"},
    {NotificationPosition::TopCenter, "top-center"},
    {NotificationPosition::TopRight, "top-right"},
};

template <typename Enum, std::size_t Count>
std::optional<Enum> parseName(const std::pair<Enum, const char *> (&names)[Count],
                              const QString &value)
{
    for (const auto &[item, name] : names) {
        if (value.compare(QLatin1String(name), Qt::CaseInsensitive) == 0) {
            return item;
        }
    }
    return std::nullopt;
}

template <typename Enum, std::size_t Count>
QString formatName(const std::pair<Enum, const char *> (&names)[Count], Enum value)
{
    for (const auto &[item, name] : names) {
        if (item == value) {
            return QString::fromLatin1(name);
        }
    }
    return {};
}

// --- Key table --------------------------------------------------------------

struct ThemeKey final {
    QString name;
    // Comment line written above the key in the template; empty continues a group.
    const char *group;
    // Applies the value; false when it is invalid.
    std::function<bool(ViewerTheme &, const QString &)> apply;
    std::function<QString(const ViewerTheme &)> format;
};

// A key for `theme.*part.*member`, read with `parse` (an optional of the
// member type, empty when invalid) and written with `format`.
template <typename Part, typename Value, typename Parse, typename Format>
ThemeKey makeKey(const QString &name, const char *group, Part ViewerTheme::*part,
                 Value Part::*member, Parse parse, Format format)
{
    return {name, group,
            [part, member, parse](ViewerTheme &theme, const QString &value) {
                const auto parsed = parse(value);
                if (parsed) {
                    (theme.*part).*member = *parsed;
                }
                return parsed.has_value();
            },
            [part, member, format](const ViewerTheme &theme) {
                return format((theme.*part).*member);
            }};
}

template <typename Part>
ThemeKey integerKey(const QString &name, const char *group, Part ViewerTheme::*part,
                    int Part::*member, int minimum, int maximum)
{
    return makeKey(
        name, group, part, member,
        [minimum, maximum](const QString &value) { return parseInteger(value, minimum, maximum); },
        [](int value) { return QString::number(value); });
}

template <typename Part>
ThemeKey radiusKey(const QString &name, const char *group, Part ViewerTheme::*part,
                   int Part::*member)
{
    return makeKey(name, group, part, member, parseRadius, formatRadius);
}

template <typename Part>
ThemeKey colorKey(const QString &name, const char *group, Part ViewerTheme::*part,
                  QColor Part::*member)
{
    return makeKey(name, group, part, member, parseColor, formatColor);
}

ThemeKey autoColorKey(const QString &name, const char *group, OverlayBoxTheme ViewerTheme::*part,
                      std::optional<QColor> OverlayBoxTheme::*member)
{
    return makeKey(name, group, part, member, parseColorOrAuto, formatColorOrAuto);
}

ThemeKey booleanKey(const QString &name, const char *group, bool MediaControlTheme::*member)
{
    return makeKey(name, group, &ViewerTheme::controls, member, parseBoolean, formatBoolean);
}

ThemeKey buttonKey(const QString &name, const char *group, ButtonMetrics MediaControlTheme::*button,
                   int ButtonMetrics::*member)
{
    return {name, group,
            [button, member](ViewerTheme &theme, const QString &value) {
                const std::optional<int> size = parseInteger(value, 8, 200);
                if (size) {
                    (theme.controls.*button).*member = *size;
                }
                return size.has_value();
            },
            [button, member](const ViewerTheme &theme) {
                return QString::number((theme.controls.*button).*member);
            }};
}

void addMediaControlKeys(std::vector<ThemeKey> &list)
{
    using C = MediaControlTheme;
    constexpr auto controls = &ViewerTheme::controls;
    list.push_back(makeKey(
        "controls.position",
        "Media controls. position: bottom-center, bottom-left, bottom-right, top-center, "
        "top-left, top-right",
        controls, &C::position,
        [](const QString &value) { return parseName(PanelPositionNames, value); },
        [](PanelPosition value) { return formatName(PanelPositionNames, value); }));
    list.push_back(integerKey("controls.edge-margin", "", controls, &C::edgeMargin, 0, 1000));
    list.push_back(integerKey("controls.vertical-inset", "", controls, &C::verticalInset, 0, 1000));
    list.push_back(booleanKey("controls.avoid-window-bars", "", &C::avoidWindowBars));
    list.push_back(integerKey("controls.max-width", "", controls, &C::maximumWidth, 120, 4000));
    list.push_back(integerKey("controls.height", "", controls, &C::height, 24, 400));
    list.push_back(integerKey("controls.video-row-height", "", controls, &C::videoRowHeight, 0, 200));
    list.push_back(colorKey("controls.background", "", controls, &C::background));
    list.push_back(colorKey("controls.border-color", "", controls, &C::borderColor));
    list.push_back(integerKey("controls.border-width", "", controls, &C::borderWidth, 0, 20));
    list.push_back(radiusKey("controls.corner-radius", "", controls, &C::cornerRadius));
    list.push_back(integerKey("controls.padding-x", "", controls, &C::horizontalPadding, 0, 200));
    list.push_back(integerKey("controls.padding-y", "", controls, &C::verticalPadding, 0, 200));
    list.push_back(integerKey("controls.spacing", "", controls, &C::itemSpacing, 0, 200));
    list.push_back(integerKey("controls.row-spacing", "", controls, &C::rowSpacing, 0, 200));
    list.push_back(booleanKey("controls.separators", "", &C::showSeparators));
    list.push_back(colorKey("controls.separator-color", "", controls, &C::separatorColor));
    list.push_back(integerKey("controls.separator-height", "", controls, &C::separatorHeight, 0, 400));
    list.push_back(buttonKey("controls.primary-button-size",
                             "Buttons (primary: open, previous and next)", &C::primaryButton,
                             &ButtonMetrics::diameter));
    list.push_back(buttonKey("controls.primary-icon-size", "", &C::primaryButton,
                             &ButtonMetrics::iconDiameter));
    list.push_back(buttonKey("controls.button-size", "", &C::utilityButton, &ButtonMetrics::diameter));
    list.push_back(buttonKey("controls.icon-size", "", &C::utilityButton,
                             &ButtonMetrics::iconDiameter));
    list.push_back(integerKey("controls.button-spacing", "", controls, &C::buttonSpacing, 0, 100));
    list.push_back(radiusKey("controls.button-radius", "", controls, &C::buttonRadius));
    list.push_back(
        integerKey("controls.button-border-width", "", controls, &C::buttonBorderWidth, 0, 10));
    list.push_back(colorKey("controls.button-background", "", controls, &C::buttonBackground));
    list.push_back(colorKey("controls.button-border-color", "", controls, &C::buttonBorderColor));
    list.push_back(
        colorKey("controls.button-hover-background", "", controls, &C::buttonHoverBackground));
    list.push_back(
        colorKey("controls.button-hover-border-color", "", controls, &C::buttonHoverBorderColor));
    list.push_back(
        colorKey("controls.button-pressed-background", "", controls, &C::buttonPressedBackground));
    list.push_back(colorKey("controls.icon-color", "", controls, &C::iconColor));
    list.push_back(colorKey("controls.text-color", "", controls, &C::textColor));
    list.push_back(booleanKey(
        "controls.full-width-sliders",
        "Sliders (image position, video position, volume). full-width-sliders = yes gives the "
        "image slider and the video seek bar a row across the whole panel",
        &C::fullWidthSliders));
    list.push_back(integerKey("controls.slider-height", "", controls, &C::sliderHeight, 8, 100));
    list.push_back(
        integerKey("controls.slider-min-width", "", controls, &C::sliderMinimumWidth, 20, 2000));
    list.push_back(
        integerKey("controls.slider-max-width", "", controls, &C::sliderMaximumWidth, 20, 4000));
    list.push_back(integerKey("controls.groove-height", "", controls, &C::grooveHeight, 1, 50));
    list.push_back(integerKey("controls.handle-size", "", controls, &C::handleSize, 2, 60));
    list.push_back(colorKey("controls.groove-color", "", controls, &C::grooveColor));
    list.push_back(colorKey("controls.fill-color", "", controls, &C::fillColor));
    list.push_back(colorKey("controls.handle-color", "", controls, &C::handleColor));
    list.push_back(colorKey("controls.handle-border-color", "", controls, &C::handleBorderColor));
}

void addNotificationKeys(std::vector<ThemeKey> &list)
{
    using N = NotificationTheme;
    constexpr auto notification = &ViewerTheme::notifications;
    list.push_back(makeKey(
        "notification.position",
        "Notifications and the loading indicator. position: top-left, top-center, top-right; "
        "the background alpha is scaled by the notification opacity preference",
        notification, &N::position,
        [](const QString &value) { return parseName(NotificationPositionNames, value); },
        [](NotificationPosition value) { return formatName(NotificationPositionNames, value); }));
    list.push_back(integerKey("notification.edge-inset", "", notification, &N::edgeInset, 0, 1000));
    list.push_back(integerKey("notification.max-width", "", notification, &N::maximumWidth, 120, 4000));
    list.push_back(colorKey("notification.background", "", notification, &N::background));
    list.push_back(colorKey("notification.border-color", "", notification, &N::borderColor));
    list.push_back(integerKey("notification.border-width", "", notification, &N::borderWidth, 0, 20));
    list.push_back(integerKey("notification.corner-radius", "", notification, &N::cornerRadius, 0, 200));
    list.push_back(
        integerKey("notification.padding-x", "", notification, &N::horizontalPadding, 0, 200));
    list.push_back(integerKey("notification.padding-y", "", notification, &N::verticalPadding, 0, 200));
    list.push_back(colorKey("notification.text-color", "", notification, &N::textColor));
    list.push_back(colorKey("notification.detail-text-color", "", notification, &N::detailTextColor));
    list.push_back(colorKey("notification.spinner-color", "", notification, &N::spinnerColor));
}

void addOverlayBoxKeys(std::vector<ThemeKey> &list, const char *prefix, const char *group,
                       OverlayBoxTheme ViewerTheme::*box, bool withShadow)
{
    const auto name = [prefix](const char *key) {
        return QString::fromLatin1(prefix) + QLatin1String(key);
    };
    using B = OverlayBoxTheme;
    list.push_back(autoColorKey(name(".background"), group, box, &B::background));
    list.push_back(autoColorKey(name(".text-color"), "", box, &B::textColor));
    if (withShadow) {
        list.push_back(autoColorKey(name(".shadow-color"), "", box, &B::shadowColor));
    }
    list.push_back(integerKey(name(".corner-radius"), "", box, &B::cornerRadius, 0, 200));
    list.push_back(integerKey(name(".padding-x"), "", box, &B::horizontalPadding, 0, 200));
    list.push_back(integerKey(name(".padding-y"), "", box, &B::verticalPadding, 0, 200));
    list.push_back(integerKey(name(".margin"), "", box, &B::margin, 0, 1000));
}

const std::vector<ThemeKey> &themeKeys()
{
    static const std::vector<ThemeKey> keys = [] {
        std::vector<ThemeKey> list;
        addMediaControlKeys(list);
        addNotificationKeys(list);
        addOverlayBoxKeys(list, "information",
                          "EXIF information box. Colors: auto follows Dark/Light; the background "
                          "alpha is scaled by the image overlay opacity preference",
                          &ViewerTheme::information, true);
        addOverlayBoxKeys(list, "counter", "Compact page counter (shown while the status bar hides)",
                          &ViewerTheme::counter, false);
        return list;
    }();
    return keys;
}

const ThemeKey *findKey(const QString &name)
{
    for (const ThemeKey &key : themeKeys()) {
        if (name == key.name) {
            return &key;
        }
    }
    return nullptr;
}

// --- Parsing ------------------------------------------------------------------

struct Entry final {
    QString key;
    QString value;
    int line;
};

struct Section final {
    QString id;
    std::vector<Entry> entries;
};

QString unquoted(QString value)
{
    if (value.size() >= 2 && (value.front() == u'"' || value.front() == u'\'') &&
        value.back() == value.front()) {
        value = value.mid(1, value.size() - 2).trimmed();
    }
    return value;
}

std::vector<Section> readSections(const QString &text, QStringList &warnings)
{
    static const QRegularExpression validId(QStringLiteral("^[a-z0-9_-]+$"));
    std::vector<Section> sections;
    Section *current = nullptr;
    bool skippingSection = false;
    QStringList lines = text.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.front().startsWith(QChar(0xFEFF))) {
        lines.front().remove(0, 1);
    }
    for (qsizetype index = 0; index < lines.size(); ++index) {
        const int lineNumber = static_cast<int>(index) + 1;
        const QString line = lines.at(index).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) ||
            line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            const QString id = line.mid(1, line.size() - 2).trimmed().toLower();
            if (!validId.match(id).hasMatch()) {
                warnings.append(QCoreApplication::translate(
                                    "ViewerTheme", "Line %1: theme names may only use letters, "
                                                   "digits, '-' and '_'; [%2] is ignored.")
                                    .arg(lineNumber)
                                    .arg(id));
                current = nullptr;
                skippingSection = true;
                continue;
            }
            skippingSection = false;
            auto existing = std::find_if(sections.begin(), sections.end(),
                                         [&id](const Section &section) { return section.id == id; });
            if (existing == sections.end()) {
                sections.push_back({id, {}});
                current = &sections.back();
            } else {
                // A repeated section continues the earlier one; later keys win.
                current = &*existing;
            }
            continue;
        }
        const qsizetype equals = line.indexOf(QLatin1Char('='));
        if (equals <= 0) {
            warnings.append(
                QCoreApplication::translate("ViewerTheme", "Line %1: expected \"key = value\".")
                    .arg(lineNumber));
            continue;
        }
        if (current == nullptr) {
            if (!skippingSection) {
                warnings.append(QCoreApplication::translate(
                                    "ViewerTheme", "Line %1: settings must follow a [theme] line.")
                                    .arg(lineNumber));
            }
            continue;
        }
        current->entries.push_back({line.left(equals).trimmed().toLower(),
                                    unquoted(line.mid(equals + 1).trimmed()), lineNumber});
    }
    return sections;
}

} // namespace

QString themeFilePath(const QString &settingsFilePath)
{
    return QDir::cleanPath(
        QDir(QFileInfo(settingsFilePath).absolutePath()).filePath(QStringLiteral("theme.ini")));
}

ThemeCatalog parseThemes(const QString &text)
{
    ThemeCatalog catalog;
    catalog.themes = builtInThemes();
    const auto indexOf = [&catalog](const QString &id) -> qsizetype {
        for (qsizetype index = 0; index < catalog.themes.size(); ++index) {
            if (catalog.themes.at(index).id == id) {
                return index;
            }
        }
        return -1;
    };

    for (const Section &section : readSections(text, catalog.warnings)) {
        const qsizetype existing = indexOf(section.id);
        ViewerTheme theme = existing >= 0 ? catalog.themes.at(existing) : catalog.theme(QString());
        if (existing < 0) {
            theme.name = section.id;
        }
        // `base` is applied first wherever it appears in the section.
        for (const Entry &entry : section.entries) {
            if (entry.key != u"base") {
                continue;
            }
            const qsizetype base = indexOf(entry.value.toLower());
            if (base < 0) {
                catalog.warnings.append(
                    QCoreApplication::translate("ViewerTheme", "Line %1: unknown base theme \"%2\".")
                        .arg(entry.line)
                        .arg(entry.value));
                continue;
            }
            const QString name = theme.name;
            theme = catalog.themes.at(base);
            theme.name = name;
        }
        theme.id = section.id;
        for (const Entry &entry : section.entries) {
            if (entry.key == u"base") {
                continue;
            }
            if (entry.key == u"name") {
                if (!entry.value.isEmpty()) {
                    theme.name = entry.value;
                }
                continue;
            }
            const ThemeKey *key = findKey(entry.key);
            if (key == nullptr) {
                catalog.warnings.append(
                    QCoreApplication::translate("ViewerTheme", "Line %1: unknown setting \"%2\".")
                        .arg(entry.line)
                        .arg(entry.key));
            } else if (!key->apply(theme, entry.value)) {
                catalog.warnings.append(QCoreApplication::translate(
                                            "ViewerTheme", "Line %1: invalid value \"%2\" for %3.")
                                            .arg(entry.line)
                                            .arg(entry.value, entry.key));
            }
        }
        if (existing >= 0) {
            catalog.themes[existing] = theme;
        } else {
            catalog.themes.append(theme);
        }
    }
    return catalog;
}

ThemeCatalog loadThemes(const QString &filePath)
{
    QFile file(filePath);
    if (filePath.isEmpty() || !file.exists()) {
        return parseThemes(QString());
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        ThemeCatalog catalog = parseThemes(QString());
        catalog.fileExists = true;
        catalog.warnings.append(
            QCoreApplication::translate("ViewerTheme", "The file could not be read: %1")
                .arg(file.errorString()));
        return catalog;
    }
    ThemeCatalog catalog = parseThemes(QString::fromUtf8(file.readAll()));
    catalog.fileExists = true;
    return catalog;
}

QString themeFileTemplate()
{
    QString text = QStringLiteral(
        "# KetupaView themes: the look of the media controls, notifications, the\n"
        "# EXIF information box and the compact page counter.\n"
        "#\n"
        "# Each [section] is a theme. Choose it in Preferences > View > Theme;\n"
        "# changes apply when this file is saved. Themes only change the look,\n"
        "# never what the controls do.\n"
        "#\n"
        "# - A section named after a built-in theme (compact, plain-black, light,\n"
        "#   glass, ocean) adjusts that theme.\n"
        "# - Any other name adds a theme. It starts from `base` (default: compact)\n"
        "#   and is listed under `name`.\n"
        "# - Only the keys you set change; leave the rest out.\n"
        "# - Colors: #rrggbb, rgb(r, g, b), rgba(r, g, b, a) with a = 0-255 or 0-100%,\n"
        "#   or a color name such as transparent.\n"
        "# - Comments must be on their own line, starting with # or ;.\n"
        "#\n"
        "# Example: the compact controls at the top, with blue notifications.\n"
        "#\n"
        "# [compact]\n"
        "# controls.position = top-center\n"
        "# notification.background = #1e3a5f\n"
        "#\n"
        "# Every key, with the compact values:\n"
        "#\n"
        "# [my-theme]\n"
        "# name = My theme\n"
        "# base = compact\n");
    const ViewerTheme defaults = builtInThemes().constFirst();
    for (const ThemeKey &key : themeKeys()) {
        if (key.group[0] != '\0') {
            text += QStringLiteral("#\n# ; %1\n").arg(QString::fromLatin1(key.group));
        }
        text += QStringLiteral("# %1 = %2\n").arg(key.name, key.format(defaults));
    }
    return text;
}

bool ensureThemeFile(const QString &filePath)
{
    if (QFileInfo::exists(filePath)) {
        return true;
    }
    if (!QDir().mkpath(QFileInfo(filePath).absolutePath())) {
        return false;
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    file.write(themeFileTemplate().toUtf8());
    return file.commit();
}

} // namespace ketupaview::ui::themes
