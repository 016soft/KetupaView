#include "integration_catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// Outside any namespace, as Q_INIT_RESOURCE requires. The catalog registers
// the resource itself, so it does not depend on another caller (such as
// IntegrationManager) having done so; registering twice is harmless.
static void initializeCatalogResource()
{
    Q_INIT_RESOURCE(os_integration);
}

namespace ketupaview::platform {
namespace {

QStringList strings(const QJsonArray &array)
{
    QStringList result;
    for (const QJsonValue &value : array) {
        if (value.isString()) {
            result.append(value.toString());
        }
    }
    return result;
}

IntegrationCatalog readCatalog()
{
    initializeCatalogResource();
    QFile file(QStringLiteral(":/integration/file-types.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonObject groups = root.value(QStringLiteral("contextGroups")).toObject();
    const QJsonObject imageGroup = groups.value(QStringLiteral("imagesAndCbz")).toObject();
    const QJsonObject archiveGroup = groups.value(QStringLiteral("zipAnd7z")).toObject();
    return {strings(root.value(QStringLiteral("fileHandlerMimeTypes")).toArray()),
            strings(root.value(QStringLiteral("fileHandlerExtensions")).toArray()),
            strings(imageGroup.value(QStringLiteral("extensions")).toArray()),
            strings(imageGroup.value(QStringLiteral("mimeTypes")).toArray()),
            strings(archiveGroup.value(QStringLiteral("extensions")).toArray()),
            strings(archiveGroup.value(QStringLiteral("mimeTypes")).toArray())};
}

} // namespace

const IntegrationCatalog &integrationCatalog()
{
    // The resource is compiled in, so the catalog cannot change at runtime.
    static const IntegrationCatalog catalog = readCatalog();
    return catalog;
}

} // namespace ketupaview::platform
