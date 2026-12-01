import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Library › Backups: database snapshots, excluding stems.
Dialog {
    id: root

    property var backups: []
    property string statusText: ""
    property string directory: ""

    function reload() {
        backups = Mixxx.Library.listBackups();
        directory = Mixxx.Library.backupDirectory();
    }
    function openFor() {
        statusText = "";
        reload();
        open();
    }
    function formatBytes(bytes) {
        if (bytes >= 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024 * 1024)).toFixed(2) + " GiB";
        if (bytes >= 1024 * 1024)
            return (bytes / (1024 * 1024)).toFixed(1) + " MiB";
        if (bytes >= 1024)
            return (bytes / 1024).toFixed(1) + " KiB";
        return bytes + " B";
    }
    function create() {
        const name = Mixxx.Library.createBackup();
        statusText = name.length > 0
                ? qsTr("Created %1.").arg(name)
                : qsTr("Could not create the backup.");
        reload();
    }
    function restore() {
        if (backupList.currentIndex < 0 || backupList.currentIndex >= backups.length)
            return;
        const name = backups[backupList.currentIndex].name;
        if (!Mixxx.Library.restoreBackup(name)) {
            statusText = qsTr("Could not stage the restore.");
            return;
        }
        statusText = qsTr("Restore staged. Restart Paramix to apply %1.").arg(name);
        reload();
    }
    function remove() {
        if (backupList.currentIndex < 0 || backupList.currentIndex >= backups.length)
            return;
        const name = backups[backupList.currentIndex].name;
        if (!Mixxx.Library.deleteBackup(name)) {
            statusText = qsTr("Could not delete the backup.");
            return;
        }
        statusText = qsTr("Deleted %1.").arg(name);
        reload();
    }
    function changeFolder() {
        const folder = Mixxx.Library.chooseFolder(qsTr("Choose backup folder"));
        if (folder.length === 0)
            return;
        if (!Mixxx.Library.setBackupDirectory(folder)) {
            statusText = qsTr("Could not use that backup folder.");
            return;
        }
        reload();
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: false
    padding: Theme.space3
    title: qsTr("Library Backups")
    width: Math.min(820, Overlay.overlay ? Overlay.overlay.width - 48 : 820)
    height: Math.min(560, Overlay.overlay ? Overlay.overlay.height - 48 : 560)

    background: Rectangle {
        border.color: Theme.borderStrong
        border.width: 1
        color: Theme.surface2
        radius: Theme.radiusMd
    }
    contentItem: ColumnLayout {
        spacing: Theme.space2

        Label {
            Layout.fillWidth: true
            color: Theme.textSecondary
            elide: Text.ElideMiddle
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: qsTr("Backup folder: %1").arg(root.directory)
        }
        ListView {
            id: backupList

            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: root.backups

            delegate: Rectangle {
                required property int index
                required property var modelData
                color: backupList.currentIndex === index
                       ? Qt.alpha(Theme.accent, 0.18)
                       : (index % 2 === 0 ? Theme.surface1 : Theme.surface0)
                height: 42
                width: backupList.width

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space2
                    anchors.rightMargin: Theme.space2
                    spacing: Theme.space2

                    Label {
                        Layout.fillWidth: true
                        color: Theme.textPrimary
                        elide: Text.ElideMiddle
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        text: modelData.name
                    }
                    Label {
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        text: modelData.created.replace("T", " ")
                    }
                    Label {
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        text: root.formatBytes(modelData.size)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: backupList.currentIndex = index
                    onDoubleClicked: root.restore()
                }
            }
        }
        Label {
            Layout.fillWidth: true
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            text: root.statusText
            visible: root.statusText.length > 0
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space2

            Button {
                text: qsTr("Create Backup")
                onClicked: root.create()
            }
            Button {
                enabled: backupList.currentIndex >= 0
                text: qsTr("Restore")
                onClicked: root.restore()
            }
            Button {
                enabled: backupList.currentIndex >= 0
                text: qsTr("Delete")
                onClicked: root.remove()
            }
            Button {
                text: qsTr("Change Folder…")
                onClicked: root.changeFolder()
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Close")
                onClicked: root.close()
            }
        }
    }
}
