#include "library/export/rekordbox/rekordboxdeviceejector.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStorageInfo>

namespace mixxx {
namespace rekordbox {

bool RekordboxDeviceEjector::eject(const QString& mountPath, QString* pError) {
    const auto setError = [pError](const QString& message) {
        if (pError) {
            *pError = message;
        }
        return false;
    };

    if (mountPath.isEmpty()) {
        return setError(QStringLiteral("No device path was supplied."));
    }
    const QFileInfo pathInfo(mountPath);
    if (!pathInfo.exists() || !pathInfo.isDir()) {
        return setError(QStringLiteral("%1 is not a mounted directory.").arg(mountPath));
    }

    const QStorageInfo storage(mountPath);
    if (!storage.isValid() || !storage.isReady()) {
        return setError(QStringLiteral("%1 is not a mounted volume.").arg(mountPath));
    }

    const QString rootPath = QDir(storage.rootPath()).absolutePath();

    QString program;
    QStringList arguments;
#if defined(Q_OS_MACOS)
    // diskutil accepts a mount point and flushes before ejecting.
    program = QStringLiteral("/usr/sbin/diskutil");
    arguments << QStringLiteral("eject") << rootPath;
#elif defined(Q_OS_LINUX)
    program = QStringLiteral("/bin/umount");
    arguments << rootPath;
#else
    return setError(QStringLiteral(
            "Safe eject is not supported on this platform; eject the device "
            "with the operating system."));
#endif

    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(10000)) {
        return setError(QStringLiteral("Could not start %1: %2")
                                .arg(program, process.errorString()));
    }
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished();
        return setError(QStringLiteral("Timed out while ejecting %1.").arg(mountPath));
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString stderrText = QString::fromLocal8Bit(process.readAllStandardError())
                                           .trimmed();
        return setError(stderrText.isEmpty()
                        ? QStringLiteral("Could not eject %1.").arg(mountPath)
                        : stderrText);
    }
    return true;
}

} // namespace rekordbox
} // namespace mixxx
