#include "qml/qmlautoreload.h"

#include <QDebug>
#include <QFileInfo>
#include <QUrl>

#include "moc_qmlautoreload.cpp"
#include "util/autofilereloader.h"

namespace mixxx {

namespace qml {

namespace {
/// Editors may report a change before the complete file has reached disk. Wait
/// for the save to settle so a reload does not parse a half-written file.
constexpr int kReloadDelayMs = 300;
} // namespace

QmlAutoReload::QmlAutoReload()
        : m_autoReloader(RuntimeLoggingCategory(QStringLiteral("qml_auto_reload"))) {
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(kReloadDelayMs);
    // Coalesce the burst of notifications a single save produces into one
    // reload, after the file has been written completely.
    connect(&m_autoReloader,
            &AutoFileReloader::fileChanged,
            this,
            [this](const QString&) {
                m_reloadTimer.start();
            });
    connect(&m_reloadTimer, &QTimer::timeout, this, &QmlAutoReload::triggered);
};

QUrl QmlAutoReload::intercept(const QUrl& url, QQmlAbstractUrlInterceptor::DataType) {
    if (!url.isLocalFile()) {
        return url;
    }
    QString filePath = url.toLocalFile();
    if (!QFileInfo(filePath).isFile()) {
        return url;
    }
    m_autoReloader.addPath(filePath);
    return url;
}

} // namespace qml
} // namespace mixxx
