#pragma once

#include "integration_catalog.h"
#include "integration_types.h"

#include <QString>
#include <QStringList>

// The per-group context-menu files of the file managers that filter their
// actions by type: a Dolphin service menu and a Nemo action for each of the
// three groups (images/CBZ/CBR, ZIP/7z/RAR, folders). Both start every
// selected path with `-- %F`, so a file name that starts with "-" stays a path.

namespace ketupaview::platform::linux_detail {

// The MIME types a group's menu entries are shown for.
QStringList groupMimes(IntegrationFeature feature, const IntegrationCatalog &catalog);

// $XDG_DATA_HOME/kio/servicemenus/ketupaview-<group>.desktop
QString serviceMenuPath(const IntegrationOptions &options, IntegrationFeature feature);

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const IntegrationCatalog &catalog);

// $XDG_DATA_HOME/nemo/actions/ketupaview-<group>.nemo_action
QString nemoActionPath(const IntegrationOptions &options, IntegrationFeature feature);

QString nemoActionBody(IntegrationFeature feature, const IntegrationOptions &options,
                       const IntegrationCatalog &catalog);

} // namespace ketupaview::platform::linux_detail
