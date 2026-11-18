#include "theme_file.h"

#include "theme_keys.h"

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
