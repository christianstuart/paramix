#include "qml/qmllibraryproxy.h"

#include <QAbstractItemModel>
#include <QDir>
#include <QFileDialog>
#include <QHash>
#include <QFileInfo>
#include <QLocale>
#include <QQmlEngine>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

#include "control/controlobject.h"
#include "library/analysis/analysisfeature.h"
#include "library/dao/analysisdao.h"
#include "library/library.h"
#include "library/library_prefs.h"
#include "library/librarybackupmanager.h"
#include "library/libraryprofiles.h"
#include "library/libraryrelocator.h"
#include "library/librarytablemodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#ifdef __ENGINEPRIME__
#include "library/export/libraryexporter.h"
#endif
#include "library/export/rekordbox/rekordboxxmlexporter.h"
#include "library/export/rekordbox/rekordboxxmlimporter.h"
#include "moc_qmllibraryproxy.cpp"
#include "preferences/colorpalettesettings.h"
#include "qml/qmlconfigproxy.h"
#include "qml/qmllibrarytracklistmodel.h"
#include "qmltrackproxy.h"
#include "sources/soundsourceproxy.h"
#include "track/trackref.h"
#include "track/cue.h"
#include "track/track.h"
#include "util/assert.h"
#include "util/db/dbconnectionpooled.h"

namespace mixxx {
namespace qml {

namespace {
const ConfigKey kHotcueDefaultColorIndexConfigKey("[Controls]", "HotcueDefaultColorIndex");
const ConfigKey kLoopDefaultColorIndexConfigKey("[Controls]", "LoopDefaultColorIndex");
const ConfigKey kJumpDefaultColorIndexConfigKey("[Controls]", "jump_default_color_index");

constexpr mixxx::audio::FrameDiff_t kMinimumAudibleLoopSizeFrames = 150;

CuePointer findDeckHotcue(QmlTrackProxy* track, int hotcueNumber) {
    if (!track || !track->internal() || hotcueNumber <= 0) {
        return {};
    }
    return track->internal()->findHotcueByIndex(hotcueNumber - 1);
}

int defaultColorIndexForType(UserSettingsPointer pConfig, mixxx::CueType cueType) {
    switch (cueType) {
    case mixxx::CueType::Loop:
        return pConfig->getValue(kLoopDefaultColorIndexConfigKey, -1);
    case mixxx::CueType::Jump:
        return pConfig->getValue(kJumpDefaultColorIndexConfigKey, -1);
    default:
        return pConfig->getValue(kHotcueDefaultColorIndexConfigKey, -1);
    }
}

mixxx::RgbColor defaultColorForType(
        UserSettingsPointer pConfig,
        const ColorPalette& palette,
        mixxx::CueType cueType) {
    const int colorIndex = defaultColorIndexForType(pConfig, cueType);
    return (colorIndex < 0 || colorIndex >= palette.size())
            ? palette.defaultColor()
            : palette.at(colorIndex);
}

void updateCueTypeAndColorIfDefault(
        UserSettingsPointer pConfig,
        const CuePointer& pCue,
        mixxx::CueType newType) {
    VERIFY_OR_DEBUG_ASSERT(pConfig && pCue) {
        return;
    }

    ColorPaletteSettings colorPaletteSettings(pConfig);
    const ColorPalette palette = colorPaletteSettings.getHotcueColorPalette();
    const mixxx::RgbColor oldDefaultColor =
            defaultColorForType(pConfig, palette, pCue->getType());
    const bool cueUsesOldDefaultColor = pCue->getColor() == oldDefaultColor;

    pCue->setType(newType);
    if (cueUsesOldDefaultColor) {
        pCue->setColor(defaultColorForType(pConfig, palette, newType));
    }
}

mixxx::audio::FramePos getCurrentPlayPositionWithQuantize(
        const TrackPointer& pTrack,
        const QString& group) {
    VERIFY_OR_DEBUG_ASSERT(pTrack) {
        return mixxx::audio::kInvalidFramePos;
    }

    const double trackSamples = ControlObject::get(
            ConfigKey(group, QStringLiteral("track_samples")));
    auto position = mixxx::audio::FramePos::fromEngineSamplePos(
            ControlObject::get(ConfigKey(group, QStringLiteral("playposition"))) *
            trackSamples);
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (ControlObject::get(ConfigKey(group, QStringLiteral("quantize"))) > 0 && pBeats) {
        mixxx::audio::FramePos nextBeatPosition;
        mixxx::audio::FramePos prevBeatPosition;
        pBeats->findPrevNextBeats(position, &prevBeatPosition, &nextBeatPosition, false);
        return (nextBeatPosition - position > position - prevBeatPosition)
                ? prevBeatPosition
                : nextBeatPosition;
    }
    return position;
}
} // namespace

QmlLibraryScannerProxy::QmlLibraryScannerProxy(LibraryScanner* libraryScanner,
        TrackCollectionManager* trackCollectionManager,
        QObject* parent)
        : QObject(parent),
          m_pLibraryScanner(libraryScanner),
          m_running(trackCollectionManager->isLibraryScanActive()),
          m_cancelling(false) {
    connect(libraryScanner,
            &LibraryScanner::progressLoading,
            this,
            &QmlLibraryScannerProxy::progress);
    connect(libraryScanner,
            &LibraryScanner::scanStarted,
            this,
            &QmlLibraryScannerProxy::started);
    connect(libraryScanner,
            &LibraryScanner::scanFinished,
            this,
            &QmlLibraryScannerProxy::finished);
    connect(this,
            &QmlLibraryScannerProxy::requestCancel,
            libraryScanner,
            &LibraryScanner::slotCancel);

    // Properties
    connect(libraryScanner,
            &LibraryScanner::scanStarted,
            this,
            [this]() {
                m_cancelling = false;
                m_running = true;
                emit cancellingChanged();
                emit runningChanged();
                emit stateChanged();
            });
    connect(libraryScanner,
            &LibraryScanner::scanFinished,
            this,
            [this]() {
                m_cancelling = false;
                m_running = false;
                emit cancellingChanged();
                emit runningChanged();
                emit stateChanged();
            });
}

QmlLibraryProxy::QmlLibraryProxy(QObject* parent)
        : QObject(parent),
          m_pModelProperty(new QmlLibraryTrackListModel(
                  QList<QmlLibraryTrackListColumn*>{}, s_pLibrary->trackTableModel(), this)),
          m_pScanner(new QmlLibraryScannerProxy(
                  s_pLibrary->trackCollectionManager()->scanner(),
                  s_pLibrary->trackCollectionManager(),
                  this)),
          m_pTrackCollectionManager(s_pLibrary->trackCollectionManager()) {
    connect(m_pScanner,
            &QmlLibraryScannerProxy::stateChanged,
            this,
            &QmlLibraryProxy::libraryScanActiveChanged);
    TrackCollectionManager* pTrackCollectionManager =
            s_pLibrary->trackCollectionManager();
    VERIFY_OR_DEBUG_ASSERT(pTrackCollectionManager) {
        return;
    }
    connect(pTrackCollectionManager,
            &TrackCollectionManager::libraryScanSummary,
            this,
            [this](const LibraryScanResultSummary&) {
                deliverPendingLibraryScanSummary();
            });
    deliverPendingLibraryScanSummary();

    AnalysisFeature* pAnalysisFeature = s_pLibrary->analysisFeature();
    if (pAnalysisFeature) {
        connect(pAnalysisFeature,
                &AnalysisFeature::analysisActiveChanged,
                this,
                &QmlLibraryProxy::analysisActiveChanged);
        connect(pAnalysisFeature,
                &AnalysisFeature::analysisProgressChanged,
                this,
                &QmlLibraryProxy::analysisProgressChanged);
    }
#ifdef __ENGINEPRIME__
    m_pLibraryExporter = s_pLibrary->makeLibraryExporter(nullptr);
    connect(s_pLibrary.get(),
            &Library::exportLibrary,
            m_pLibraryExporter.get(),
            &mixxx::LibraryExporter::slotRequestExport);
    connect(s_pLibrary.get(),
            &Library::exportCrate,
            m_pLibraryExporter.get(),
            &mixxx::LibraryExporter::slotRequestExportWithInitialCrate);
    connect(s_pLibrary.get(),
            &Library::exportPlaylist,
            m_pLibraryExporter.get(),
            &mixxx::LibraryExporter::slotRequestExportWithInitialPlaylist);
#endif
}

QmlLibraryProxy::~QmlLibraryProxy() = default;

bool QmlLibraryProxy::analysisActive() const {
    const AnalysisFeature* pAnalysisFeature =
            s_pLibrary ? s_pLibrary->analysisFeature() : nullptr;
    return pAnalysisFeature && pAnalysisFeature->isAnalysisActive();
}

int QmlLibraryProxy::analysisProgress() const {
    const AnalysisFeature* pAnalysisFeature =
            s_pLibrary ? s_pLibrary->analysisFeature() : nullptr;
    return pAnalysisFeature ? pAnalysisFeature->analysisProgress() : 0;
}

int QmlLibraryProxy::analysisCurrent() const {
    const AnalysisFeature* pAnalysisFeature =
            s_pLibrary ? s_pLibrary->analysisFeature() : nullptr;
    return pAnalysisFeature ? pAnalysisFeature->analysisCurrent() : 0;
}

int QmlLibraryProxy::analysisTotal() const {
    const AnalysisFeature* pAnalysisFeature =
            s_pLibrary ? s_pLibrary->analysisFeature() : nullptr;
    return pAnalysisFeature ? pAnalysisFeature->analysisTotal() : 0;
}

QString QmlLibraryProxy::analysisTrackTitle() const {
    const AnalysisFeature* pAnalysisFeature =
            s_pLibrary ? s_pLibrary->analysisFeature() : nullptr;
    return pAnalysisFeature ? pAnalysisFeature->analysisTrackTitle() : QString();
}

void QmlLibraryProxy::refreshWaveformCacheDiskUsage() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary && QmlConfigProxy::get()) {
        return;
    }

    AnalysisDao analysisDao(QmlConfigProxy::get());
    const QSqlDatabase dbConnection =
            mixxx::DbConnectionPooled(s_pLibrary->dbConnectionPool());
    const size_t byteCount =
            analysisDao.getDiskUsageInBytes(
                    dbConnection, AnalysisDao::TYPE_WAVEFORM) +
            analysisDao.getDiskUsageInBytes(
                    dbConnection, AnalysisDao::TYPE_WAVESUMMARY);
    const QString diskUsage =
            QLocale().formattedDataSize(byteCount, 1, QLocale::DataSizeSIFormat);
    if (m_waveformCacheDiskUsage == diskUsage) {
        return;
    }
    m_waveformCacheDiskUsage = diskUsage;
    emit waveformCacheDiskUsageChanged();
}

bool QmlLibraryProxy::clearCachedWaveforms() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary && QmlConfigProxy::get()) {
        return false;
    }

    AnalysisDao analysisDao(QmlConfigProxy::get());
    const QSqlDatabase dbConnection =
            mixxx::DbConnectionPooled(s_pLibrary->dbConnectionPool());
    const bool waveformDeleted = analysisDao.deleteAnalysesByType(
            dbConnection, AnalysisDao::TYPE_WAVEFORM);
    const bool summaryDeleted = analysisDao.deleteAnalysesByType(
            dbConnection, AnalysisDao::TYPE_WAVESUMMARY);
    refreshWaveformCacheDiskUsage();
    return waveformDeleted && summaryDeleted;
}

QStringList QmlLibraryProxy::availableKeys() const {
    QStringList keys;
    if (!m_pTrackCollectionManager) {
        return keys;
    }
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    if (!query.exec(QStringLiteral(
                "SELECT DISTINCT key FROM library "
                "WHERE key IS NOT NULL AND key <> '' "
                "AND COALESCE(mixxx_deleted, 0) = 0 ORDER BY key"))) {
        return keys;
    }
    while (query.next()) {
        keys.append(query.value(0).toString());
    }
    return keys;
}

QVariantList QmlLibraryProxy::missingTracks() const {
    QVariantList result;
    if (!m_pTrackCollectionManager) {
        return result;
    }
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    if (!query.exec(QStringLiteral(
                "SELECT library.id, library.title, library.artist, "
                "library.album, track_locations.location "
                "FROM library JOIN track_locations "
                "ON track_locations.id = library.location "
                "WHERE track_locations.fs_deleted = 1 "
                "ORDER BY library.artist, library.title"))) {
        return result;
    }
    while (query.next()) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), query.value(0).toString());
        row.insert(QStringLiteral("title"), query.value(1).toString());
        row.insert(QStringLiteral("artist"), query.value(2).toString());
        row.insert(QStringLiteral("album"), query.value(3).toString());
        row.insert(QStringLiteral("location"), query.value(4).toString());
        result.append(row);
    }
    return result;
}

bool QmlLibraryProxy::relocateTrack(const QString& trackId, const QString& path) {
    if (!m_pTrackCollectionManager) {
        return false;
    }
    bool ok = false;
    const int id = trackId.toInt(&ok);
    if (!ok || id <= 0) {
        return false;
    }
    LibraryRelocator relocator(m_pTrackCollectionManager->internalCollection());
    if (!relocator.relocate(TrackId(QVariant(id)), path)) {
        return false;
    }
    emit missingTracksChanged();
    return true;
}

int QmlLibraryProxy::autoRelocateTracks(const QStringList& trackIds,
        const QString& root) {
    if (!m_pTrackCollectionManager) {
        return 0;
    }
    QList<TrackId> ids;
    for (const QString& trackId : trackIds) {
        bool ok = false;
        const int id = trackId.toInt(&ok);
        if (ok && id > 0) {
            ids.append(TrackId(QVariant(id)));
        }
    }
    LibraryRelocator relocator(m_pTrackCollectionManager->internalCollection());
    const int relocated = relocator.autoRelocate(ids, {root});
    emit missingTracksChanged();
    return relocated;
}

int QmlLibraryProxy::removeMissingTracks(const QStringList& trackIds) {
    if (!m_pTrackCollectionManager) {
        return 0;
    }
    QList<TrackRef> refs;
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    for (const QString& trackId : trackIds) {
        bool ok = false;
        const int id = trackId.toInt(&ok);
        if (!ok || id <= 0) {
            continue;
        }
        query.prepare(QStringLiteral(
                "SELECT track_locations.location FROM track_locations "
                "JOIN library ON library.location = track_locations.id "
                "WHERE library.id = :id"));
        query.bindValue(QStringLiteral(":id"), id);
        if (query.exec() && query.next()) {
            refs.append(TrackRef::fromFilePath(
                    query.value(0).toString(), TrackId(QVariant(id))));
        }
    }
    if (!refs.isEmpty()) {
        m_pTrackCollectionManager->purgeTracks(refs);
        emit missingTracksChanged();
    }
    return refs.size();
}

QString QmlLibraryProxy::chooseRelocateFile(const QString& suggestedPath) const {
    const QFileInfo suggested(suggestedPath);
    const QString filter = tr("Audio Files (%1);;All Files (*)")
                                   .arg(SoundSourceProxy::getSupportedFileNamePatterns()
                                                   .join(QLatin1Char(' ')));
    return QFileDialog::getOpenFileName(nullptr,
            tr("Relocate Track"),
            suggested.absolutePath(),
            filter);
}

QString QmlLibraryProxy::chooseFolder(const QString& title) const {
    return QFileDialog::getExistingDirectory(nullptr, title, QDir::homePath());
}

void QmlLibraryProxy::showMissingFiles() {
    emit missingFilesRequested();
}

QVariantList QmlLibraryProxy::findDuplicates() const {
    QVariantList result;
    if (!m_pTrackCollectionManager) {
        return result;
    }
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    if (!query.exec(QStringLiteral(
                "SELECT library.id, library.title, library.artist, "
                "track_locations.location, library.duration "
                "FROM library JOIN track_locations "
                "ON track_locations.id = library.location "
                "WHERE COALESCE(library.mixxx_deleted, 0) = 0 "
                "AND TRIM(library.title) <> '' "
                "ORDER BY library.title COLLATE NOCASE, library.artist COLLATE NOCASE"))) {
        return result;
    }

    QHash<QString, QList<QVariantMap>> groups;
    while (query.next()) {
        const QString title = query.value(1).toString();
        const QString artist = query.value(2).toString();
        const QString key = title.trimmed().toCaseFolded() +
                QChar(0x1f) + artist.trimmed().toCaseFolded();
        QVariantMap row;
        row.insert(QStringLiteral("id"), query.value(0).toString());
        row.insert(QStringLiteral("title"), title);
        row.insert(QStringLiteral("artist"), artist);
        row.insert(QStringLiteral("path"), query.value(3).toString());
        row.insert(QStringLiteral("present"),
                QFileInfo(query.value(3).toString()).isFile());
        row.insert(QStringLiteral("duration"), query.value(4).toDouble());
        groups[key].append(row);
    }

    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        if (it.value().size() < 2) {
            continue;
        }
        QVariantMap group;
        group.insert(QStringLiteral("title"),
                it.value().first().value(QStringLiteral("title")));
        group.insert(QStringLiteral("artist"),
                it.value().first().value(QStringLiteral("artist")));
        QVariantList tracks;
        for (const QVariantMap& track : it.value()) {
            tracks.append(track);
        }
        group.insert(QStringLiteral("tracks"), tracks);
        result.append(group);
    }
    std::sort(result.begin(), result.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value(QStringLiteral("title")).toString().compare(
                       b.toMap().value(QStringLiteral("title")).toString(),
                       Qt::CaseInsensitive) < 0;
    });
    return result;
}

int QmlLibraryProxy::removeTracksFromCollection(const QStringList& trackIds) {
    if (!m_pTrackCollectionManager) {
        return 0;
    }
    QList<TrackId> ids;
    for (const QString& trackId : trackIds) {
        bool ok = false;
        const int id = trackId.toInt(&ok);
        if (ok && id > 0) {
            ids.append(TrackId(QVariant(id)));
        }
    }
    if (ids.isEmpty()) {
        return 0;
    }
    QList<TrackRef> refs;
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    for (const TrackId& id : ids) {
        query.prepare(QStringLiteral(
                "SELECT track_locations.location FROM track_locations "
                "JOIN library ON library.location = track_locations.id "
                "WHERE library.id = :id"));
        query.bindValue(QStringLiteral(":id"), id.toVariant());
        if (query.exec() && query.next()) {
            refs.append(TrackRef::fromFilePath(query.value(0).toString(), id));
        }
    }
    if (refs.isEmpty()) {
        return 0;
    }
    m_pTrackCollectionManager->purgeTracks(refs);
    emit missingTracksChanged();
    return refs.size();
}

void QmlLibraryProxy::showDuplicates() {
    emit duplicatesRequested();
}

QVariantList QmlLibraryProxy::libraryProfiles() const {
    QVariantList result;
    LibraryProfileManager manager;
    for (const LibraryProfile& profile : manager.profiles()) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), profile.id);
        row.insert(QStringLiteral("name"), profile.name);
        row.insert(QStringLiteral("path"), profile.path);
        row.insert(QStringLiteral("current"), profile.current);
        row.insert(QStringLiteral("isDefault"), profile.isDefault);
        result.append(row);
    }
    return result;
}

bool QmlLibraryProxy::addLibraryProfile(const QString& name, const QString& path) {
    LibraryProfileManager manager;
    return manager.addProfile(name, path);
}

bool QmlLibraryProxy::switchLibraryProfile(const QString& path) {
    LibraryProfileManager manager;
    return manager.switchProfile(path);
}

void QmlLibraryProxy::useDefaultLibraryProfile() {
    LibraryProfileManager manager;
    manager.switchProfile(QString());
}

void QmlLibraryProxy::showLibraryProfiles() {
    emit libraryProfilesRequested();
}

namespace {

std::unique_ptr<LibraryBackupManager> makeBackupManager() {
    Library* pLibrary = QmlLibraryProxy::get();
    const UserSettingsPointer pConfig = QmlConfigProxy::get();
    if (pLibrary == nullptr || !pConfig) {
        return nullptr;
    }
    return std::make_unique<LibraryBackupManager>(
            pLibrary->trackCollectionManager()->internalCollection(), pConfig);
}

} // namespace

QVariantList QmlLibraryProxy::listBackups() const {
    QVariantList result;
    const auto manager = makeBackupManager();
    if (!manager) {
        return result;
    }
    for (const LibraryBackup& backup : manager->listBackups()) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), backup.name);
        row.insert(QStringLiteral("path"), backup.path);
        row.insert(QStringLiteral("size"), backup.sizeBytes);
        row.insert(QStringLiteral("created"), backup.created);
        result.append(row);
    }
    return result;
}

QString QmlLibraryProxy::createBackup() {
    const auto manager = makeBackupManager();
    if (!manager) {
        return QString();
    }
    return manager->createBackup();
}

bool QmlLibraryProxy::deleteBackup(const QString& name) {
    const auto manager = makeBackupManager();
    return manager && manager->deleteBackup(name);
}

bool QmlLibraryProxy::restoreBackup(const QString& name) {
    const auto manager = makeBackupManager();
    return manager && manager->restoreBackup(name);
}

QString QmlLibraryProxy::backupDirectory() const {
    const auto manager = makeBackupManager();
    return manager ? manager->backupDirectory() : QString();
}

bool QmlLibraryProxy::setBackupDirectory(const QString& path) {
    const auto manager = makeBackupManager();
    return manager && manager->setBackupDirectory(path);
}

void QmlLibraryProxy::showBackups() {
    emit backupsRequested();
}

QString QmlLibraryProxy::chooseXmlExportFile() const {
    return QFileDialog::getSaveFileName(nullptr,
            tr("Export Collection as XML"),
            QDir::homePath() + QStringLiteral("/collection.xml"),
            tr("rekordbox XML (*.xml)"));
}

bool QmlLibraryProxy::exportCollectionXml(const QString& path) {
    if (!m_pTrackCollectionManager || path.isEmpty()) {
        return false;
    }
    rekordbox::RekordboxXmlExporter exporter(m_pTrackCollectionManager);
    return exporter.exportToFile(path);
}

QString QmlLibraryProxy::chooseXmlImportFile() const {
    return QFileDialog::getOpenFileName(nullptr,
            tr("Import Collection from XML"),
            QDir::homePath(),
            tr("rekordbox XML (*.xml)"));
}

bool QmlLibraryProxy::importCollectionXml(const QString& path) {
    if (!m_pTrackCollectionManager || path.isEmpty()) {
        return false;
    }
    rekordbox::RekordboxXmlImporter importer(m_pTrackCollectionManager);
    const rekordbox::RekordboxXmlImportResult result = importer.importFromFile(path);

    // The summary dialog is generic; reuse it so the import reports its
    // outcome the same way a library scan does.
    if (!result.success) {
        const QString details = result.skippedTracks.join(QLatin1Char('\n'));
        emit libraryScanSummaryAvailable(
                tr("Import Collection from XML"), result.error, details);
        return false;
    }

    const QString text = tr("Added %1 track(s) and reused %2. "
                            "Created %3 playlist(s) and %4 folder(s); "
                            "%5 playlist(s) replaced, %6 cue(s) imported.")
                                 .arg(result.tracksAdded)
                                 .arg(result.tracksReused)
                                 .arg(result.playlistsCreated)
                                 .arg(result.foldersCreated)
                                 .arg(result.playlistsReplaced)
                                 .arg(result.cuesImported);
    QStringList details;
    if (result.tracksSkipped > 0) {
        details.append(tr("%n track(s) were skipped.", nullptr, result.tracksSkipped));
        details.append(result.skippedTracks.join(QLatin1Char('\n')));
    }
    emit libraryScanSummaryAvailable(
            tr("Import Collection from XML"), text, details.join(QLatin1Char('\n')));
    return true;
}

void QmlLibraryProxy::deliverPendingLibraryScanSummary() {
    const auto pendingResult = m_pTrackCollectionManager->takePendingLibraryScanSummary();
    if (!pendingResult) {
        return;
    }
    const auto& result = *pendingResult;
    const UserSettingsPointer pConfig = QmlConfigProxy::get();
    if (!pConfig ||
            !pConfig->getValue<bool>(
                    mixxx::library::prefs::kShowScanSummaryConfigKey, true)) {
        return;
    }
    if (result.autoscan &&
            result.numNewTracks == 0 &&
            result.numNewMissingTracks == 0 &&
            result.numRediscoveredTracks == 0) {
        return;
    }

    const QString title = tr("Library scan finished");
    if (result.noDirectoriesConfigured) {
        emit libraryScanSummaryAvailable(title,
                tr("No music directories configured for scanning."),
                tr("Add directories in the library preferences."));
        return;
    }

    const QString text = tr("Scan took %1").arg(result.durationString);
    QStringList details;
    if (result.numNewTracks == 0 &&
            result.numMovedTracks == 0 &&
            result.numNewMissingTracks == 0 &&
            result.numRediscoveredTracks == 0) {
        details.append(tr("No changes detected."));
    } else {
        if (result.numNewTracks != 0) {
            details.append(tr("%n new track(s) found", nullptr, result.numNewTracks));
        }
        if (result.numMovedTracks != 0) {
            details.append(
                    tr("%n moved track(s) detected", nullptr, result.numMovedTracks));
        }
        if (result.numNewMissingTracks != 0) {
            details.append(tr("%n track(s) missing (%1 total)",
                    nullptr,
                    result.numNewMissingTracks)
                            .arg(result.numMissingTracks));
        }
        if (result.numRediscoveredTracks != 0) {
            details.append(tr("%n track(s) rediscovered",
                    nullptr,
                    result.numRediscoveredTracks));
        }
    }
    details.append(tr("%n track(s) in total", nullptr, result.tracksTotal));
    emit libraryScanSummaryAvailable(title, text, details.join(QLatin1Char('\n')));
}

QmlLibraryTrackListModel* QmlLibraryProxy::model() const {
    // Same instance as the `model` property. Creating a new model on every
    // call would hand out models QML may keep referencing.
    return m_pModelProperty;
}
void QmlLibraryProxy::analyze(const QmlTrackProxy* track) const {
    VERIFY_OR_DEBUG_ASSERT(track && track->internal()) {
        return;
    }
    emit s_pLibrary->analyzeTracks({track->internal()->getId()});
}

void QmlLibraryProxy::createCrate() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    s_pLibrary->slotCreateCrate();
}

void QmlLibraryProxy::createPlaylist() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    s_pLibrary->slotCreatePlaylist();
}

bool QmlLibraryProxy::enginePrimeExportAvailable() const {
#ifdef __ENGINEPRIME__
    return true;
#else
    return false;
#endif
}

void QmlLibraryProxy::exportLibrary() {
#ifdef __ENGINEPRIME__
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    emit s_pLibrary->exportLibrary();
#endif
}

bool QmlLibraryProxy::rekordboxExportAvailable() const {
#ifdef __REKORDBOX__
    return true;
#else
    return false;
#endif
}

void QmlLibraryProxy::exportLibraryToRekordbox() {
#ifdef __REKORDBOX__
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    if (m_pLibraryExporter) {
        m_pLibraryExporter->slotRequestRekordboxExport();
    }
#endif
}

void QmlLibraryProxy::rescanLibrary() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    if (libraryScanActive()) {
        return;
    }
    TrackCollectionManager* pTrackCollectionManager =
            s_pLibrary->trackCollectionManager();
    VERIFY_OR_DEBUG_ASSERT(pTrackCollectionManager) {
        return;
    }
    pTrackCollectionManager->startLibraryScan();
}

void QmlLibraryProxy::searchInCurrentView() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    s_pLibrary->slotSearchInCurrentView();
}

void QmlLibraryProxy::searchInTracksLibrary() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    s_pLibrary->slotSearchInAllTracks();
}

void QmlLibraryProxy::showAutoDJ() {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return;
    }
    s_pLibrary->showAutoDJ();
}

QString QmlLibraryProxy::deckHotcueLabel(
        QmlTrackProxy* track,
        int hotcueNumber) const {
    const CuePointer pCue = findDeckHotcue(track, hotcueNumber);
    return pCue ? pCue->getLabel() : QString();
}

bool QmlLibraryProxy::setDeckHotcueLabel(
        QmlTrackProxy* track,
        int hotcueNumber,
        const QString& label) {
    const CuePointer pCue = findDeckHotcue(track, hotcueNumber);
    if (!pCue) {
        return false;
    }
    pCue->setLabel(label);
    return true;
}

bool QmlLibraryProxy::setDeckHotcueType(
        QmlTrackProxy* track,
        const QString& group,
        int hotcueNumber,
        const QString& action) {
    const CuePointer pCue = findDeckHotcue(track, hotcueNumber);
    if (!pCue) {
        return false;
    }

    UserSettingsPointer pConfig = QmlConfigProxy::get();
    VERIFY_OR_DEBUG_ASSERT(pConfig) {
        return false;
    }

    const TrackPointer pTrack = track->internal();
    if (action == QStringLiteral("standard")) {
        if (pCue->getType() != mixxx::CueType::HotCue) {
            updateCueTypeAndColorIfDefault(pConfig, pCue, mixxx::CueType::HotCue);
        }
        return true;
    }

    if (action == QStringLiteral("loop-auto")) {
        Cue::StartAndEndPositions cueStartEnd = pCue->getStartAndEndPosition();
        if (pCue->getType() == mixxx::CueType::Jump) {
            const auto endPosition = cueStartEnd.endPosition;
            if (cueStartEnd.endPosition < cueStartEnd.startPosition) {
                cueStartEnd.endPosition = cueStartEnd.startPosition;
                cueStartEnd.startPosition = endPosition;
            }
            pCue->setStartAndEndPosition(cueStartEnd.startPosition, cueStartEnd.endPosition);
        }
        if (!cueStartEnd.endPosition.isValid() ||
                cueStartEnd.endPosition <= cueStartEnd.startPosition) {
            const double beatloopSize = ControlObject::get(
                    ConfigKey(group, QStringLiteral("beatloop_size")));
            const mixxx::BeatsPointer pBeats = pTrack->getBeats();
            if (beatloopSize <= 0 || !pBeats) {
                return false;
            }
            const auto position = pBeats->findNBeatsFromPosition(
                    cueStartEnd.startPosition, beatloopSize);
            if (position <= pCue->getPosition()) {
                return false;
            }
            pCue->setEndPosition(position);
        }
        updateCueTypeAndColorIfDefault(pConfig, pCue, mixxx::CueType::Loop);
        return true;
    }

    if (action == QStringLiteral("loop-manual")) {
        if (pCue->getType() == mixxx::CueType::Jump &&
                pCue->getPosition() > pCue->getEndPosition()) {
            Cue::StartAndEndPositions cueStartEnd = pCue->getStartAndEndPosition();
            const auto endPosition = cueStartEnd.endPosition;
            cueStartEnd.endPosition = cueStartEnd.startPosition;
            cueStartEnd.startPosition = endPosition;
            pCue->setStartAndEndPosition(cueStartEnd.startPosition, cueStartEnd.endPosition);
        }
        const auto newPosition = getCurrentPlayPositionWithQuantize(pTrack, group);
        if (newPosition <= pCue->getPosition()) {
            return false;
        }
        pCue->setEndPosition(newPosition);
        updateCueTypeAndColorIfDefault(pConfig, pCue, mixxx::CueType::Loop);
        return true;
    }

    if (action == QStringLiteral("jump-auto")) {
        Cue::StartAndEndPositions cueStartEnd = pCue->getStartAndEndPosition();
        if (pCue->getType() == mixxx::CueType::Loop ||
                pCue->getType() == mixxx::CueType::Jump) {
            const auto endPosition = cueStartEnd.endPosition;
            cueStartEnd.endPosition = cueStartEnd.startPosition;
            cueStartEnd.startPosition = endPosition;
        }
        if (!cueStartEnd.endPosition.isValid()) {
            const auto newPosition = getCurrentPlayPositionWithQuantize(pTrack, group);
            if (std::abs(newPosition - cueStartEnd.startPosition) <=
                    kMinimumAudibleLoopSizeFrames) {
                return false;
            }
            cueStartEnd.endPosition = newPosition;
        }
        pCue->setStartAndEndPosition(cueStartEnd.startPosition, cueStartEnd.endPosition);
        updateCueTypeAndColorIfDefault(pConfig, pCue, mixxx::CueType::Jump);
        return true;
    }

    if (action == QStringLiteral("jump-manual")) {
        Cue::StartAndEndPositions cueStartEnd = pCue->getStartAndEndPosition();
        const auto newPosition = getCurrentPlayPositionWithQuantize(pTrack, group);
        if (newPosition == cueStartEnd.startPosition) {
            return false;
        }
        cueStartEnd.endPosition = newPosition;
        pCue->setStartAndEndPosition(cueStartEnd.startPosition, cueStartEnd.endPosition);
        updateCueTypeAndColorIfDefault(pConfig, pCue, mixxx::CueType::Jump);
        return true;
    }

    return false;
}

QmlLibraryProxy::JumpDirection QmlLibraryProxy::deckHotcueJumpDirection(
        QmlTrackProxy* track,
        const QString& group,
        int hotcueNumber) const {
    const CuePointer pCue = findDeckHotcue(track, hotcueNumber);
    if (!pCue) {
        return JumpDirection::Impossible;
    }

    if (pCue->getType() == mixxx::CueType::HotCue) {
        const Cue::StartAndEndPositions cueStartEnd = pCue->getStartAndEndPosition();
        auto newPosition = cueStartEnd.endPosition;
        if (!newPosition.isValid()) {
            newPosition = getCurrentPlayPositionWithQuantize(track->internal(), group);
        }
        if (!newPosition.isValid() ||
                std::abs(newPosition - cueStartEnd.startPosition) <=
                        kMinimumAudibleLoopSizeFrames) {
            return JumpDirection::Impossible;
        }
        return newPosition < cueStartEnd.startPosition
                ? JumpDirection::Forward
                : JumpDirection::Backward;
    }

    const bool isForward = pCue->getType() != mixxx::CueType::Jump ||
            pCue->getPosition() > pCue->getEndPosition();
    return isForward ? JumpDirection::Forward : JumpDirection::Backward;
}

void QmlLibraryProxy::cleanupDeckHotcuePopup(
        QmlTrackProxy* track,
        int hotcueNumber) {
    const CuePointer pCue = findDeckHotcue(track, hotcueNumber);
    if (pCue &&
            pCue->getType() == mixxx::CueType::HotCue &&
            pCue->getEndPosition().isValid()) {
        pCue->setEndPosition(mixxx::audio::FramePos());
    }
}

// static
QmlLibraryProxy* QmlLibraryProxy::create(QQmlEngine* pQmlEngine, QJSEngine* pJsEngine) {
    // The implementation of this method is mostly taken from the code example
    // that shows the replacement for `qmlRegisterSingletonInstance()` when
    // using `QML_SINGLETON`.
    // https://doc.qt.io/qt-6/qqmlengine.html#QML_SINGLETON

    // The instance has to exist before it is used. We cannot replace it.
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        qWarning() << "Library hasn't been registered yet";
        return nullptr;
    }
    return new QmlLibraryProxy(pQmlEngine);
}

QmlLibraryProxy::AddResult QmlLibraryProxy::addSource(
        const QUrl& newPath) {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        qWarning() << "Library hasn't been registered yet!";
        return QmlLibraryProxy::AddResult::InvalidOrMissingDirectory;
    }
    QDir directory(newPath.toLocalFile());
    Sandbox::createSecurityTokenForDir(directory);
    return static_cast<QmlLibraryProxy::AddResult>(
            s_pLibrary->trackCollectionManager()->addDirectory(
                    mixxx::FileInfo(newPath.toLocalFile())));
}

QmlLibraryProxy::RemoveResult QmlLibraryProxy::removeSource(
        const QUrl& oldPath, SourceRemovalType removalType) {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        qWarning() << "Library hasn't been registered yet!";
        return QmlLibraryProxy::RemoveResult::NotFound;
    }

    DirectoryDAO::RemoveResult result =
            s_pLibrary->trackCollectionManager()->removeDirectory(
                    mixxx::FileInfo(oldPath.toLocalFile()));
    if (result != DirectoryDAO::RemoveResult::Ok) {
        return static_cast<QmlLibraryProxy::RemoveResult>(result);
    }

    switch (removalType) {
    case SourceRemovalType::KeepTracks:
        break;
    case SourceRemovalType::HideTracks:
        // Mark all tracks in this directory as deleted but DON'T purge them
        // in case the user re-adds them manually.
        s_pLibrary->trackCollectionManager()->hideAllTracks(oldPath.toLocalFile());
        break;
    case SourceRemovalType::PurgeTracks:
        // The user requested that we purge all metadata.
        s_pLibrary->trackCollectionManager()->purgeAllTracks(oldPath.toLocalFile());
        break;
    default:
        DEBUG_ASSERT(!"unreachable");
    }
    return static_cast<QmlLibraryProxy::RemoveResult>(result);
}

QmlLibraryProxy::RelocateResult QmlLibraryProxy::relinkSource(
        const QUrl& oldPath, const QUrl& newPath) {
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        qWarning() << "Library hasn't been registered yet!";
        return QmlLibraryProxy::RelocateResult::SqlError;
    }
    return static_cast<QmlLibraryProxy::RelocateResult>(
            s_pLibrary->trackCollectionManager()->relocateDirectory(
                    oldPath.toLocalFile(), newPath.toLocalFile()));
}

// Static
qsizetype QmlLibraryProxy::sources_count(QQmlListProperty<QmlLibrarySource>* pList) {
    VERIFY_OR_DEBUG_ASSERT(pList && pList->object && s_pLibrary) {
        return 0;
    }
    return s_pLibrary->trackCollectionManager()
            ->internalCollection()
            ->getRootDirectories()
            .size();
}

// Static
QmlLibrarySource* QmlLibraryProxy::sources_at(
        QQmlListProperty<QmlLibrarySource>* pList, qsizetype index) {
    VERIFY_OR_DEBUG_ASSERT(pList && pList->object) {
        return nullptr;
    }
    VERIFY_OR_DEBUG_ASSERT(s_pLibrary) {
        return nullptr;
    }
    return make_qml_owned<QmlLibrarySource>(
            s_pLibrary->trackCollectionManager()
                    ->internalCollection()
                    ->getRootDirectories()
                    .at(index));
}

// Static
void QmlLibraryProxy::sources_clear(QQmlListProperty<QmlLibrarySource>*) {
    DEBUG_ASSERT(!"unsupported operation");
}

} // namespace qml
} // namespace mixxx
