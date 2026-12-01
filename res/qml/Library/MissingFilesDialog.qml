import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// File > Missing Files: tracks whose audio file the last scan could not find.
Dialog {
    id: root

    property var tracks: []
    property string statusText: ""

    function reload() {
        tracks = Mixxx.Library.missingTracks();
        if (tracks.length === 0) {
            statusText = qsTr("No missing files.");
        }
    }
    function openFor() {
        statusText = "";
        reload();
        open();
    }
    function currentTrack() {
        if (trackList.currentIndex < 0 || trackList.currentIndex >= tracks.length)
            return null;
        return tracks[trackList.currentIndex];
    }
    function relocateCurrent() {
        const track = currentTrack();
        if (!track)
            return;
        const path = Mixxx.Library.chooseRelocateFile(track.location);
        if (path.length === 0)
            return;
        if (!Mixxx.Library.relocateTrack(track.id, path))
            statusText = qsTr("Could not relocate that track.");
        reload();
    }
    function autoRelocateAll() {
        if (tracks.length === 0)
            return;
        const folder = Mixxx.Library.chooseFolder(qsTr("Auto Relocate"));
        if (folder.length === 0)
            return;
        const ids = [];
        for (let i = 0; i < tracks.length; ++i)
            ids.push(tracks[i].id);
        const relocated = Mixxx.Library.autoRelocateTracks(ids, folder);
        statusText = qsTr("Relocated %1 of %2 track(s).").arg(relocated).arg(ids.length);
        reload();
    }
    function deleteAll() {
        const ids = [];
        for (let i = 0; i < tracks.length; ++i)
            ids.push(tracks[i].id);
        const removed = Mixxx.Library.removeMissingTracks(ids);
        statusText = qsTr("Removed %1 track(s) from the collection.").arg(removed);
        reload();
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: false
    padding: Theme.space3
    title: qsTr("Missing Files")
    width: Math.min(900, Overlay.overlay ? Overlay.overlay.width - 48 : 900)
    height: Math.min(640, Overlay.overlay ? Overlay.overlay.height - 48 : 640)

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
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            text: qsTr("%1 track(s) need a file location.").arg(root.tracks.length)
            wrapMode: Text.WordWrap
        }
        ListView {
            id: trackList

            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: root.tracks

            delegate: Rectangle {
                required property int index
                required property var modelData
                color: trackList.currentIndex === index
                       ? Qt.alpha(Theme.accent, 0.18)
                       : (index % 2 === 0 ? Theme.surface1 : Theme.surface0)
                height: 44
                width: trackList.width

                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.space2
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1

                    Text {
                        color: Theme.textPrimary
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        text: modelData.title.length > 0 ? modelData.title : qsTr("(untitled)")
                        width: parent.width
                    }
                    Text {
                        color: Theme.textMuted
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        text: (modelData.artist.length > 0 ? modelData.artist + " — " : "") + modelData.location
                        width: parent.width
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: trackList.currentIndex = index
                    onDoubleClicked: root.relocateCurrent()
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
                enabled: trackList.currentIndex >= 0
                text: qsTr("Relocate…")
                onClicked: root.relocateCurrent()
            }
            Button {
                enabled: root.tracks.length > 0
                text: qsTr("Auto Relocate…")
                onClicked: root.autoRelocateAll()
            }
            Button {
                enabled: root.tracks.length > 0
                text: qsTr("Remove from Collection")
                onClicked: root.deleteAll()
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Refresh")
                onClicked: root.reload()
            }
            Button {
                text: qsTr("Close")
                onClicked: root.close()
            }
        }
    }
    Connections {
        function onMissingTracksChanged() {
            root.reload();
        }

        target: Mixxx.Library
    }
}
