#pragma once
#include <qqmlintegration.h>

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <Qt>
#include <memory>

#include "library/dao/directorydao.h"
#include "library/scanner/libraryscanner.h"
#include "library/trackcollectionmanager.h"
#include "qml/qmllibrarytracklistmodel.h"
#include "util/parented_ptr.h"

class AnalysisFeature;
class Library;
class KeyboardEventFilter;

namespace mixxx {
class LibraryExporter;
namespace qml {

class QmlLibrarySource : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString path MEMBER m_path CONSTANT)
    Q_PROPERTY(uint totalSecond MEMBER m_totalSecond CONSTANT)
    Q_PROPERTY(uint trackCount MEMBER m_trackCount CONSTANT)
    QML_NAMED_ELEMENT(LibrarySource)
    QML_UNCREATABLE("Only accessible via Mixxx.Library.sources")
  public:
    QmlLibrarySource(const DirectoryDAO::RootDirectoryInfo& record)
            : m_path(record.path),
              m_totalSecond(record.totalSecond),
              m_trackCount(record.trackCount) {
    }

  private:
    QString m_path;
    uint m_totalSecond;
    uint m_trackCount;
};

class QmlLibraryScannerProxy : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(bool cancelling READ isCancelling NOTIFY cancellingChanged)
    QML_NAMED_ELEMENT(LibraryScanner)
    QML_UNCREATABLE("Only accessible via Mixxx.Library.scanner")
  public:
    QmlLibraryScannerProxy(
            LibraryScanner* libraryScanner,
            TrackCollectionManager* trackCollectionManager,
            QObject* parent);

    bool isRunning() const {
        return m_running;
    }

    bool isCancelling() const {
        return m_cancelling;
    }

    Q_INVOKABLE void start() {
        m_running = true;
        m_pLibraryScanner->scan();
        emit runningChanged();
        emit stateChanged();
    }

    Q_INVOKABLE void cancel() {
        m_cancelling = true;
        emit cancellingChanged();
        emit stateChanged();
        emit requestCancel();
    }

  signals:
    void progress(const QString& path);
    void started();
    void finished();

    /// Emitted whenever any of the state properties changed.
    void stateChanged();
    void runningChanged();
    void cancellingChanged();

    void requestStart();
    void requestCancel();

  private:
    LibraryScanner* m_pLibraryScanner;
    bool m_running;
    bool m_cancelling;
};

class QmlLibraryProxy : public QObject {
    Q_OBJECT
    Q_PROPERTY(mixxx::qml::QmlLibraryTrackListModel* model MEMBER m_pModelProperty CONSTANT)
    Q_PROPERTY(QQmlListProperty<mixxx::qml::QmlLibrarySource> sources READ sources CONSTANT)
    Q_PROPERTY(mixxx::qml::QmlLibraryScannerProxy* scanner MEMBER m_pScanner CONSTANT)
    Q_PROPERTY(bool libraryScanActive READ libraryScanActive NOTIFY libraryScanActiveChanged)
    Q_PROPERTY(bool enginePrimeExportAvailable READ enginePrimeExportAvailable CONSTANT)
    Q_PROPERTY(bool rekordboxExportAvailable READ rekordboxExportAvailable CONSTANT)
    Q_PROPERTY(QString waveformCacheDiskUsage READ waveformCacheDiskUsage NOTIFY
                    waveformCacheDiskUsageChanged)
    Q_PROPERTY(bool analysisActive READ analysisActive NOTIFY analysisActiveChanged)
    // Percent, 0..100 aggregate over all scheduled tracks
    Q_PROPERTY(int analysisProgress READ analysisProgress NOTIFY analysisProgressChanged)
    Q_PROPERTY(int analysisCurrent READ analysisCurrent NOTIFY analysisProgressChanged)
    Q_PROPERTY(int analysisTotal READ analysisTotal NOTIFY analysisProgressChanged)
    Q_PROPERTY(QString analysisTrackTitle READ analysisTrackTitle NOTIFY
                    analysisProgressChanged)
    QML_NAMED_ELEMENT(Library)
    QML_SINGLETON

  public:
    enum class AddResult {
        Ok,
        AlreadyWatching,
        InvalidOrMissingDirectory,
        UnreadableDirectory,
        SqlError,
    };
    Q_ENUM(AddResult);
    enum class RemoveResult {
        Ok,
        NotFound,
        SqlError,
    };
    Q_ENUM(RemoveResult);
    enum class RelocateResult {
        Ok,
        InvalidOrMissingDirectory,
        UnreadableDirectory,
        SqlError,
    };
    Q_ENUM(RelocateResult);
    enum class SourceRemovalType {
        KeepTracks,
        HideTracks,
        PurgeTracks
    };
    Q_ENUM(SourceRemovalType);
    enum class JumpDirection {
        Impossible,
        Forward,
        Backward,
    };
    Q_ENUM(JumpDirection);

    explicit QmlLibraryProxy(QObject* parent = nullptr);
    ~QmlLibraryProxy() override;

    static QmlLibraryProxy* create(QQmlEngine* pQmlEngine, QJSEngine* pJsEngine);
    static void registerLibrary(std::shared_ptr<Library> pLibrary) {
        s_pLibrary = std::move(pLibrary);
    }

    static Library* get() {
        return s_pLibrary.get();
    }

    QString waveformCacheDiskUsage() const {
        return m_waveformCacheDiskUsage;
    }
    bool analysisActive() const;
    int analysisProgress() const;
    int analysisCurrent() const;
    int analysisTotal() const;
    QString analysisTrackTitle() const;
    Q_INVOKABLE void refreshWaveformCacheDiskUsage();
    Q_INVOKABLE bool clearCachedWaveforms();
    /// Distinct musical keys in the collection, for the track filter.
    Q_INVOKABLE QStringList availableKeys() const;

    /// Missing Files manager.
    Q_INVOKABLE QVariantList missingTracks() const;
    Q_INVOKABLE bool relocateTrack(const QString& trackId, const QString& path);
    Q_INVOKABLE int autoRelocateTracks(const QStringList& trackIds,
            const QString& root);
    Q_INVOKABLE int removeMissingTracks(const QStringList& trackIds);
    Q_INVOKABLE QString chooseRelocateFile(const QString& suggestedPath) const;
    Q_INVOKABLE QString chooseFolder(const QString& title) const;
    Q_INVOKABLE void showMissingFiles();

    /// Duplicate finder: groups of collection tracks sharing title + artist.
    Q_INVOKABLE QVariantList findDuplicates() const;
    Q_INVOKABLE int removeTracksFromCollection(const QStringList& trackIds);
    Q_INVOKABLE void showDuplicates();

    /// Library profiles (restart-based settings directories).
    Q_INVOKABLE QVariantList libraryProfiles() const;
    Q_INVOKABLE bool addLibraryProfile(const QString& name, const QString& path);
    Q_INVOKABLE bool switchLibraryProfile(const QString& path);
    Q_INVOKABLE void useDefaultLibraryProfile();
    Q_INVOKABLE void showLibraryProfiles();

    /// Library backups.
    Q_INVOKABLE QVariantList listBackups() const;
    Q_INVOKABLE QString createBackup();
    Q_INVOKABLE bool deleteBackup(const QString& name);
    Q_INVOKABLE bool restoreBackup(const QString& name);
    Q_INVOKABLE QString backupDirectory() const;
    Q_INVOKABLE bool setBackupDirectory(const QString& path);
    Q_INVOKABLE void showBackups();

    /// rekordbox `DJ_PLAYLISTS` XML export and import.
    Q_INVOKABLE QString chooseXmlExportFile() const;
    Q_INVOKABLE bool exportCollectionXml(const QString& path);
    Q_INVOKABLE QString chooseXmlImportFile() const;
    Q_INVOKABLE bool importCollectionXml(const QString& path);

    QQmlListProperty<QmlLibrarySource> sources() {
        return {this,
                nullptr,
                nullptr,
                &QmlLibraryProxy::sources_count,
                &QmlLibraryProxy::sources_at,
                &QmlLibraryProxy::sources_clear};
    }

    Q_INVOKABLE mixxx::qml::QmlLibraryProxy::AddResult addSource(const QUrl& newPath);
    Q_INVOKABLE mixxx::qml::QmlLibraryProxy::RemoveResult removeSource(
            const QUrl& oldPath,
            mixxx::qml::QmlLibraryProxy::SourceRemovalType type);
    Q_INVOKABLE mixxx::qml::QmlLibraryProxy::RelocateResult relinkSource(
            const QUrl& oldPath, const QUrl& newPath);

    static void registerKeyboardEventFilter(std::shared_ptr<KeyboardEventFilter> pKeyboard) {
        s_pKeyboard = std::move(pKeyboard);
    }

    static KeyboardEventFilter* getKeyboard() {
        return s_pKeyboard.get();
    }

    QmlLibraryTrackListModel* model() const;
    bool libraryScanActive() const {
        return m_pTrackCollectionManager &&
                m_pTrackCollectionManager->isLibraryScanActive();
    }
    bool enginePrimeExportAvailable() const;
    bool rekordboxExportAvailable() const;

    Q_INVOKABLE void analyze(const mixxx::qml::QmlTrackProxy* track) const;
    Q_INVOKABLE void createCrate();
    Q_INVOKABLE void createPlaylist();
    Q_INVOKABLE void exportLibrary();
    Q_INVOKABLE void exportLibraryToRekordbox();
    Q_INVOKABLE void rescanLibrary();
    Q_INVOKABLE void searchInCurrentView();
    Q_INVOKABLE void searchInTracksLibrary();
    Q_INVOKABLE void showAutoDJ();
    Q_INVOKABLE QString deckHotcueLabel(
            mixxx::qml::QmlTrackProxy* track,
            int hotcueNumber) const;
    Q_INVOKABLE bool setDeckHotcueLabel(
            mixxx::qml::QmlTrackProxy* track,
            int hotcueNumber,
            const QString& label);
    Q_INVOKABLE bool setDeckHotcueType(
            mixxx::qml::QmlTrackProxy* track,
            const QString& group,
            int hotcueNumber,
            const QString& action);
    Q_INVOKABLE mixxx::qml::QmlLibraryProxy::JumpDirection deckHotcueJumpDirection(
            mixxx::qml::QmlTrackProxy* track,
            const QString& group,
            int hotcueNumber) const;
    Q_INVOKABLE void cleanupDeckHotcuePopup(
            mixxx::qml::QmlTrackProxy* track,
            int hotcueNumber);

  signals:
    void missingFilesRequested();
    void missingTracksChanged();
    void duplicatesRequested();
    void libraryProfilesRequested();
    void backupsRequested();
    void libraryScanActiveChanged();
    void waveformCacheDiskUsageChanged();
    void analysisActiveChanged();
    void analysisProgressChanged();
    void libraryScanSummaryAvailable(
            const QString& title,
            const QString& text,
            const QString& informativeText);

  private:
    void deliverPendingLibraryScanSummary();
    static inline std::shared_ptr<Library> s_pLibrary;

    QString m_waveformCacheDiskUsage;

    /// This needs to be a plain pointer because it's used as a `Q_PROPERTY` member variable.
    QmlLibraryTrackListModel* m_pModelProperty;
    QmlLibraryScannerProxy* m_pScanner;
    TrackCollectionManager* m_pTrackCollectionManager;

    static qsizetype sources_count(QQmlListProperty<QmlLibrarySource>* property);
    static QmlLibrarySource* sources_at(
            QQmlListProperty<QmlLibrarySource>* property, qsizetype index);
    static void sources_clear(QQmlListProperty<QmlLibrarySource>* property);
    static inline std::shared_ptr<KeyboardEventFilter> s_pKeyboard;
#ifdef __ENGINEPRIME__
    std::unique_ptr<mixxx::LibraryExporter> m_pLibraryExporter;
#endif
};

} // namespace qml
} // namespace mixxx
