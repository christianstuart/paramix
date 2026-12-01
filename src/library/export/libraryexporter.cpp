#include "library/export/libraryexporter.h"

#include <QMessageBox>
#include <QProgressDialog>

#include "library/export/engineprimeexportjob.h"
#include "library/export/engineprimeexportrequest.h"
#ifdef __REKORDBOX__
#include "library/export/rekordbox/rekordboxdeviceejector.h"
#include "library/export/rekordbox/rekordboxexportjob.h"
#include "library/export/rekordbox/rekordboxexportrequest.h"
#endif
#include "moc_libraryexporter.cpp"
#include "util/parented_ptr.h"

namespace mixxx {

LibraryExporter::LibraryExporter(QWidget* parent,
        UserSettingsPointer pConfig,
        TrackCollectionManager* pTrackCollectionManager)
        : QWidget{parent},
          m_pConfig{std::move(pConfig)},
          m_pTrackCollectionManager{pTrackCollectionManager} {
}

void LibraryExporter::requestExportWithOptionalInitialSelection(
        std::optional<CrateId> initialSelectedCrateId,
        std::optional<int> initialSelectedPlaylistId) {
    if (!m_pDialog) {
        m_pDialog = make_parented<DlgLibraryExport>(
                this, m_pConfig, m_pTrackCollectionManager);
        connect(m_pDialog.get(),
                &DlgLibraryExport::startEnginePrimeExport,
                this,
                &LibraryExporter::beginEnginePrimeExport);
#ifdef __REKORDBOX__
        connect(m_pDialog.get(),
                &DlgLibraryExport::startRekordboxExport,
                this,
                &LibraryExporter::beginRekordboxExport);
#endif
    } else {
        m_pDialog->show();
        m_pDialog->raise();
        m_pDialog->setWindowState(
                (m_pDialog->windowState() & ~Qt::WindowMinimized) |
                Qt::WindowActive);
    }

    m_pDialog->refresh();
    m_pDialog->setInitialSelection(initialSelectedCrateId, initialSelectedPlaylistId);
}

#ifdef __REKORDBOX__
void LibraryExporter::slotRequestRekordboxExport() {
    requestExportWithOptionalInitialSelection(std::nullopt, std::nullopt);
    if (m_pDialog) {
        m_pDialog->selectRekordboxTarget();
    }
}
#endif

void LibraryExporter::beginEnginePrimeExport(
        QSharedPointer<EnginePrimeExportRequest> pRequest) {
    // Note that the job will run in a background thread.
    auto pJobThread = make_parented<EnginePrimeExportJob>(
            this,
            m_pTrackCollectionManager,
            pRequest);
    connect(pJobThread, &EnginePrimeExportJob::finished, pJobThread, &QObject::deleteLater);

    // TODO(XXX) The conclusion of the export (succeeded/failed) could be better
    //  presented as a user notification, rather than using a message box, if
    //  such functionality is added to Mixxx.
    connect(pJobThread,
            &EnginePrimeExportJob::completed,
            this,
            [](int numTracks, int numCrates, int numPlaylists) {
                QMessageBox::information(nullptr,
                        tr("Export Completed"),
                        QString{tr("Exported %1 track(s), %2 crate(s), and %3 playlist(s).")}
                                .arg(numTracks)
                                .arg(numCrates)
                                .arg(numPlaylists));
            });
    connect(pJobThread,
            &EnginePrimeExportJob::failed,
            this,
            [](const QString& message) {
                QMessageBox::critical(nullptr, tr("Export Failed"), message);
            });

    // Construct a dialog to monitor job progress and offer cancellation.
    auto pProgressDlg = make_parented<QProgressDialog>(this);
    pProgressDlg->setLabelText(tr("Exporting to Engine DJ..."));
    pProgressDlg->setMinimumDuration(0);
    connect(pJobThread,
            &EnginePrimeExportJob::jobMaximum,
            pProgressDlg,
            &QProgressDialog::setMaximum);
    connect(pJobThread,
            &EnginePrimeExportJob::jobProgress,
            pProgressDlg,
            &QProgressDialog::setValue);
    connect(pJobThread, &EnginePrimeExportJob::finished, pProgressDlg, &QObject::deleteLater);
    connect(pProgressDlg,
            &QProgressDialog::canceled,
            pJobThread,
            &EnginePrimeExportJob::slotCancel);

    pJobThread->start();
}

#ifdef __REKORDBOX__
void LibraryExporter::beginRekordboxExport(
        QSharedPointer<RekordboxExportRequest> pRequest) {
    // Note that the job will run in a background thread.
    auto pJobThread = make_parented<rekordbox::RekordboxExportJob>(
            this,
            m_pTrackCollectionManager,
            pRequest);
    connect(pJobThread, &rekordbox::RekordboxExportJob::finished, pJobThread, &QObject::deleteLater);

    connect(pJobThread,
            &rekordbox::RekordboxExportJob::completed,
            this,
            [this, pRequest](int numTracks, int numPlaylists) {
                QMessageBox::information(nullptr,
                        tr("Export Completed"),
                        tr("Exported %1 track(s) and %2 playlist(s).")
                                .arg(numTracks)
                                .arg(numPlaylists));
                const QString devicePath = pRequest->deviceRoot.absolutePath();
                if (QMessageBox::question(nullptr,
                            tr("Eject Device"),
                            tr("Eject %1 now?").arg(devicePath),
                            QMessageBox::Yes | QMessageBox::No,
                            QMessageBox::No) != QMessageBox::Yes) {
                    return;
                }
                QString error;
                if (!rekordbox::RekordboxDeviceEjector::eject(devicePath, &error)) {
                    QMessageBox::warning(nullptr, tr("Eject Failed"), error);
                }
            });
    connect(pJobThread,
            &rekordbox::RekordboxExportJob::failed,
            this,
            [](const QString& message) {
                QMessageBox::critical(nullptr, tr("Export Failed"), message);
            });

    auto pProgressDlg = make_parented<QProgressDialog>(this);
    pProgressDlg->setLabelText(tr("Exporting to rekordbox..."));
    pProgressDlg->setMinimumDuration(0);
    connect(pJobThread,
            &rekordbox::RekordboxExportJob::jobMaximum,
            pProgressDlg,
            &QProgressDialog::setMaximum);
    connect(pJobThread,
            &rekordbox::RekordboxExportJob::jobProgress,
            pProgressDlg,
            &QProgressDialog::setValue);
    connect(pJobThread, &rekordbox::RekordboxExportJob::finished, pProgressDlg, &QObject::deleteLater);
    connect(pProgressDlg,
            &QProgressDialog::canceled,
            pJobThread,
            &rekordbox::RekordboxExportJob::slotCancel);

    pJobThread->start();
}
#endif

} // namespace mixxx
