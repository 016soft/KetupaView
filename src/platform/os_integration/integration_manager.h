#pragma once

#include "integration_types.h"

namespace ketupaview::platform {

class IntegrationManager final {
public:
    explicit IntegrationManager(IntegrationOptions options = {});

    [[nodiscard]] QVector<IntegrationState> inspect() const;
    [[nodiscard]] QVector<IntegrationResult> apply(
        const QVector<IntegrationRequest> &requests) const;
    [[nodiscard]] static QString statusName(IntegrationStatus status);

private:
    IntegrationOptions options_;
};

} // namespace ketupaview::platform
