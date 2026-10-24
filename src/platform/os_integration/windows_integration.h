#pragma once

#include "integration_types.h"

namespace ketupaview::platform {

[[nodiscard]] bool isWindowsInstalledRegistration(const QString &executablePath);
[[nodiscard]] QVector<IntegrationState> inspectWindowsIntegrations(
    const IntegrationOptions &options);
[[nodiscard]] QVector<IntegrationResult> applyWindowsIntegrations(
    const IntegrationOptions &options, const QVector<IntegrationRequest> &requests);

} // namespace ketupaview::platform
