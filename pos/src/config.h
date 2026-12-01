#pragma once
#include <QByteArray>
#include <QString>

namespace Config {
// Base URL of the API. Override with POSIFLORA_API if the server is elsewhere.
inline QString apiBaseUrl() {
    const QByteArray env = qgetenv("POSIFLORA_API");
    if (!env.isEmpty()) {
        return QString::fromUtf8(env);
    }
    return QStringLiteral("http://localhost:8080");
}
} // namespace Config
