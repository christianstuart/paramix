#pragma once

#include <QString>

namespace mixxx {
namespace rekordbox {

/// Best-effort safe eject for the volume that holds an export.
class RekordboxDeviceEjector {
  public:
    /// Flushes and unmounts the volume containing `mountPath`.
    ///
    /// Returns false and sets `pError` when the path is not a mounted volume or
    /// the platform has no supported eject command.
    static bool eject(const QString& mountPath, QString* pError = nullptr);
};

} // namespace rekordbox
} // namespace mixxx
