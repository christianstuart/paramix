import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Tracks sharing title and artist, with a one-click cleanup that keeps the
/// first copy in each group.
Dialog {
    id: root

    property var groups: []
    property string statusText: ""

    function reload() {
        groups = Mixxx.Library.findDuplicates();
        if (groups.length === 0)
            statusText = qsTr("No duplicate tracks found.");
    }
    function openFor() {
        statusText = "";
        reload();
        open();
    }
    function removeGroup(index) {
        const tracks = groups[index].tracks;
        const ids = [];
        for (let i = 1; i < tracks.length; ++i)
            ids.push(tracks[i].id);
        const removed = Mixxx.Library.removeTracksFromCollection(ids);
        statusText = qsTr("Removed %1 duplicate track(s).").arg(removed);
        reload();
    }
    function removeAll() {
        const ids = [];
        for (let i = 0; i < groups.length; ++i) {
            const tracks = groups[i].tracks;
            for (let j = 1; j < tracks.length; ++j)
                ids.push(tracks[j].id);
        }
        const removed = Mixxx.Library.removeTracksFromCollection(ids);
        statusText = qsTr("Removed %1 duplicate track(s).").arg(removed);
        reload();
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: false
    padding: Theme.space3
    title: qsTr("Duplicate Tracks")
    width: Math.min(860, Overlay.overlay ? Overlay.overlay.width - 48 : 860)
    height: Math.min(620, Overlay.overlay ? Overlay.overlay.height - 48 : 620)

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
            text: qsTr("%1 duplicate group(s). The first copy is kept unless you remove it yourself.")
                      .arg(root.groups.length)
            wrapMode: Text.WordWrap
        }
        ListView {
            id: groupList

            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: root.groups
            spacing: 1

            delegate: Rectangle {
                id: groupRow

                required property int index
                required property var modelData
                color: index % 2 === 0 ? Theme.surface1 : Theme.surface0
                height: groupContent.implicitHeight + 2 * Theme.space2
                width: groupList.width

                ColumnLayout {
                    id: groupContent

                    anchors.left: parent.left
                    anchors.leftMargin: Theme.space2
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space2
                    anchors.top: parent.top
                    anchors.topMargin: Theme.space2
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: Theme.fontWeightBold
                            text: modelData.title + (modelData.artist.length > 0 ? " — " + modelData.artist : "")
                        }
                        Button {
                            font.pixelSize: Theme.fontSizeXs
                            text: qsTr("Keep first")
                            onClicked: root.removeGroup(groupRow.index)
                        }
                    }
                    Repeater {
                        model: modelData.tracks

                        Label {
                            Layout.fillWidth: true
                            color: Theme.textMuted
                            elide: Text.ElideMiddle
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            text: modelData.path + (modelData.present ? "" : " (" + qsTr("missing") + ")")
                        }
                    }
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

            Button {
                enabled: root.groups.length > 0
                text: qsTr("Remove all duplicates")
                onClicked: root.removeAll()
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
}
