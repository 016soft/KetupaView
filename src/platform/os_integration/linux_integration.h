#pragma once

#include "integration_types.h"

namespace ketupaview::platform {

[[nodiscard]] QVector<IntegrationState> inspectLinuxIntegrations(
    const IntegrationOptions &options);
[[nodiscard]] QVector<IntegrationResult> applyLinuxIntegrations(
    const IntegrationOptions &options, const QVector<IntegrationRequest> &requests);

} // namespace ketupaview::platform
