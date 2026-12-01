import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Library › Library Profiles: choose a settings directory (and its database).
/// Switching always restarts Paramix.
Dialog {
    id: root

    property var profiles: []
    property string statusText: ""

    function reload() {
        profiles = Mixxx.Library.libraryProfiles();
    }
    function openFor() {
        newName.text = "";
        statusText = "";
        reload();
        open();
    }
    function addProfile() {
        const folder = Mixxx.Library.chooseFolder(qsTr("Choose a library folder"));
        if (folder.length === 0)
            return;
        if (!Mixxx.Library.addLibraryProfile(newName.text, folder)) {
            statusText = qsTr("Could not add that library profile.");
            return;
        }
        newName.text = "";
        reload();
    }
    function openSelected() {
        if (profileList.currentIndex < 0 || profileList.currentIndex >= profiles.length)
            return;
        const profile = profiles[profileList.currentIndex];
        if (profile.current) {
            statusText = qsTr("That library is already open.");
            return;
        }
        if (profile.isDefault)
            Mixxx.Library.useDefaultLibraryProfile();
        else
            Mixxx.Library.switchLibraryProfile(profile.path);
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: false
    padding: Theme.space3
    title: qsTr("Library Profiles")
    width: Math.min(700, Overlay.overlay ? Overlay.overlay.width - 48 : 700)
    height: Math.min(520, Overlay.overlay ? Overlay.overlay.height - 48 : 520)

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
            text: qsTr("Each profile has its own library database. Opening one restarts Paramix.")
            wrapMode: Text.WordWrap
        }
        ListView {
            id: profileList

            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: root.profiles

            delegate: Rectangle {
                required property int index
                required property var modelData
                color: profileList.currentIndex === index
                       ? Qt.alpha(Theme.accent, 0.18)
                       : (index % 2 === 0 ? Theme.surface1 : Theme.surface0)
                height: 52
                width: profileList.width

                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.space2
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1

                    Row {
                        spacing: Theme.space1

                        Text {
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: Theme.fontWeightBold
                            text: modelData.name
                        }
                        Text {
                            color: Theme.accent
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            text: modelData.current ? qsTr("(current)") : ""
                        }
                    }
                    Text {
                        color: Theme.textMuted
                        elide: Text.ElideMiddle
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        text: modelData.path
                        width: parent.width
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: profileList.currentIndex = index
                    onDoubleClicked: root.openSelected()
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space2

            TextField {
                id: newName

                Layout.preferredWidth: 200
                font.family: Theme.fontFamily
                placeholderText: qsTr("New profile name")
            }
            Button {
                text: qsTr("New Library…")
                onClicked: root.addProfile()
            }
            Item { Layout.fillWidth: true }
            Button {
                enabled: profileList.currentIndex >= 0
                text: qsTr("Open")
                onClicked: root.openSelected()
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
                text: qsTr("Use Default Library")
                onClicked: Mixxx.Library.useDefaultLibraryProfile()
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Close")
                onClicked: root.close()
            }
        }
    }
}
