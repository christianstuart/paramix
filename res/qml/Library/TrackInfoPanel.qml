import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Persistent information panel for the selected track. It edits the same
/// TrackProxy fields as the classic Properties dialog, so the dirty-track save
/// path persists the changes.
Rectangle {
    id: root

    property var track: null
    implicitWidth: 300
    color: Theme.surface1

    component InfoLabel: Label {
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
    component InfoField: ColumnLayout {
        id: fieldRoot

        property string label
        property string value
        signal commit(string value)
        Layout.fillWidth: true
        spacing: 1

        InfoLabel {
            text: fieldRoot.label
        }
        TextField {
            id: field

            Layout.fillWidth: true
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            selectByMouse: true
            text: fieldRoot.value
            onEditingFinished: fieldRoot.commit(field.text)
        }
        onValueChanged: field.text = value
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        color: Theme.border
        height: 1
        y: 0
    }
    ScrollView {
        anchors.fill: parent
        anchors.margins: Theme.space2
        clip: true

        ColumnLayout {
            width: parent.width
            spacing: Theme.space2

            Image {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredHeight: 150
                Layout.preferredWidth: 150
                asynchronous: true
                fillMode: Image.PreserveAspectFit
                source: root.track ? root.track.coverArtUrl : ""
                sourceSize: Qt.size(300, 300)
            }
            Label {
                Layout.fillWidth: true
                color: Theme.textPrimary
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMd
                font.weight: Theme.fontWeightBold
                text: root.track ? root.track.title : qsTr("No track selected")
                visible: !root.track
            }
            InfoField {
                label: qsTr("Title")
                value: root.track ? root.track.title : ""
                onCommit: value => { if (root.track) root.track.title = value; }
            }
            InfoField {
                label: qsTr("Artist")
                value: root.track ? root.track.artist : ""
                onCommit: value => { if (root.track) root.track.artist = value; }
            }
            InfoField {
                label: qsTr("Album")
                value: root.track ? root.track.album : ""
                onCommit: value => { if (root.track) root.track.album = value; }
            }
            InfoField {
                label: qsTr("Album artist")
                value: root.track ? root.track.albumArtist : ""
                onCommit: value => { if (root.track) root.track.albumArtist = value; }
            }
            InfoField {
                label: qsTr("Composer")
                value: root.track ? root.track.composer : ""
                onCommit: value => { if (root.track) root.track.composer = value; }
            }
            InfoField {
                label: qsTr("Genre")
                value: root.track ? root.track.genre : ""
                onCommit: value => { if (root.track) root.track.genre = value; }
            }
            InfoField {
                label: qsTr("Grouping")
                value: root.track ? root.track.grouping : ""
                onCommit: value => { if (root.track) root.track.grouping = value; }
            }
            InfoField {
                label: qsTr("Year")
                value: root.track ? root.track.year : ""
                onCommit: value => { if (root.track) root.track.year = value; }
            }
            InfoField {
                label: qsTr("Track #")
                value: root.track ? root.track.trackNumber : ""
                onCommit: value => { if (root.track) root.track.trackNumber = value; }
            }
            InfoField {
                label: qsTr("Key")
                value: root.track ? root.track.keyText : ""
                onCommit: value => { if (root.track) root.track.keyText = value; }
            }
            InfoField {
                label: qsTr("Comment")
                value: root.track ? root.track.comment : ""
                onCommit: value => { if (root.track) root.track.comment = value; }
            }
            InfoField {
                label: qsTr("Label")
                value: root.track ? root.track.label : ""
                onCommit: value => { if (root.track) root.track.label = value; }
            }
            InfoField {
                label: qsTr("Original artist")
                value: root.track ? root.track.originalArtist : ""
                onCommit: value => { if (root.track) root.track.originalArtist = value; }
            }
            InfoField {
                label: qsTr("Remixer")
                value: root.track ? root.track.remixer : ""
                onCommit: value => { if (root.track) root.track.remixer = value; }
            }
            InfoField {
                label: qsTr("Lyricist")
                value: root.track ? root.track.lyricist : ""
                onCommit: value => { if (root.track) root.track.lyricist = value; }
            }
            InfoField {
                label: qsTr("Mix name")
                value: root.track ? root.track.mixName : ""
                onCommit: value => { if (root.track) root.track.mixName = value; }
            }
            InfoField {
                label: qsTr("Disc number")
                value: root.track ? root.track.discNumber : ""
                onCommit: value => { if (root.track) root.track.discNumber = value; }
            }
            InfoField {
                label: qsTr("Release date")
                value: root.track ? root.track.releaseDate : ""
                onCommit: value => { if (root.track) root.track.releaseDate = value; }
            }
            InfoField {
                label: qsTr("Message")
                value: root.track ? root.track.message : ""
                onCommit: value => { if (root.track) root.track.message = value; }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                InfoLabel {
                    text: qsTr("File created")
                }
                Label {
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    text: root.track ? root.track.fileCreated.toLocaleString() : ""
                }
            }
            CheckBox {
                Layout.fillWidth: true
                text: qsTr("Publish")
                checked: root.track ? root.track.publish : false
                onClicked: { if (root.track) root.track.publish = checked; }
            }
            CheckBox {
                Layout.fillWidth: true
                text: qsTr("Hot cue auto-load")
                checked: root.track ? root.track.hotcueAutoload : false
                onClicked: { if (root.track) root.track.hotcueAutoload = checked; }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                InfoLabel {
                    text: qsTr("Rating")
                }
                Row {
                    spacing: 2

                    Repeater {
                        model: 5

                        Text {
                            color: root.track && index < root.track.stars
                                   ? Theme.accent : Theme.textMuted
                            font.pixelSize: Theme.fontSizeLg
                            text: "★"

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    if (root.track)
                                        root.track.stars = index + 1;
                                }
                            }
                        }
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                text: root.track ? root.track.trackLocationUrl.toString() : ""
                wrapMode: Text.WrapAnywhere
            }
        }
    }
}
