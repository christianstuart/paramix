import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// The My Tag panel for the selected tracks.
///
/// A tick sets the tag on every selected track; an untick removes it from all
/// of them. With no selection the boxes are disabled, as in rekordbox.
Dialog {
    id: root

    property var trackIds: []
    property var categories: []
    property var commonIds: []
    property int editingTagId: -1
    property string errorText: ""

    function reload() {
        categories = Mixxx.MyTags.categories();
        commonIds = Mixxx.MyTags.commonTags(trackIds);
    }
    function openFor(ids) {
        trackIds = ids ?? [];
        editingTagId = -1;
        errorText = "";
        reload();
        open();
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: false
    padding: Theme.space3
    title: qsTr("My Tags")
    width: 430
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
            text: root.trackIds.length === 0
                  ? qsTr("Select one or more tracks to edit My Tags.")
                  : qsTr("%1 track(s) selected").arg(root.trackIds.length)
            wrapMode: Text.WordWrap
        }
        ScrollView {
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: Theme.space2

                Repeater {
                    model: root.categories

                    ColumnLayout {
                        id: categoryBlock

                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space1

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space1

                            Label {
                                Layout.fillWidth: true
                                color: Theme.textPrimary
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                                font.weight: Theme.fontWeightBold
                                text: categoryBlock.modelData.name
                            }
                            Button {
                                enabled: root.trackIds.length > 0
                                font.pixelSize: Theme.fontSizeSm
                                text: "+"
                                onClicked: {
                                    if (Mixxx.MyTags.createTag(categoryBlock.modelData.id) < 0)
                                        root.errorText = qsTr("This category is full.");
                                }
                            }
                        }
                        Repeater {
                            model: categoryBlock.modelData.tags

                            RowLayout {
                                id: tagRow

                                required property var modelData
                                Layout.fillWidth: true
                                spacing: Theme.space1

                                CheckBox {
                                    enabled: root.trackIds.length > 0
                                    checked: root.commonIds.indexOf(tagRow.modelData.id) >= 0
                                    onClicked: Mixxx.MyTags.setTag(root.trackIds, tagRow.modelData.id, checked)
                                }
                                Label {
                                    id: tagLabel

                                    Layout.fillWidth: true
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeSm
                                    text: tagRow.modelData.name
                                    visible: root.editingTagId !== tagRow.modelData.id

                                    MouseArea {
                                        acceptedButtons: Qt.RightButton
                                        anchors.fill: parent
                                        onClicked: mouse => {
                                            tagMenu.tagId = tagRow.modelData.id;
                                            tagMenu.popup();
                                            mouse.accepted = true;
                                        }
                                    }
                                }
                                TextField {
                                    Layout.fillWidth: true
                                    font.family: Theme.fontFamily
                                    text: tagRow.modelData.name
                                    visible: root.editingTagId === tagRow.modelData.id
                                    onAccepted: {
                                        if (!Mixxx.MyTags.renameTag(tagRow.modelData.id, text, root.trackIds))
                                            root.errorText = qsTr("That name is already used.");
                                        root.editingTagId = -1;
                                    }
                                    onEditingFinished: root.editingTagId = -1
                                }
                            }
                        }
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            color: Theme.danger
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            text: root.errorText
            visible: root.errorText.length > 0
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space2

            CheckBox {
                text: qsTr("Add My Tag to the Comments")
                checked: Mixxx.MyTags.writeComments
                onToggled: Mixxx.MyTags.writeComments = checked
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Close")
                onClicked: root.close()
            }
        }
    }
    Menu {
        id: tagMenu

        property int tagId: -1

        MenuItem {
            text: qsTr("Rename")
            onTriggered: root.editingTagId = tagMenu.tagId
        }
        MenuItem {
            text: qsTr("Delete")
            onTriggered: Mixxx.MyTags.deleteTag(tagMenu.tagId)
        }
    }
    Connections {
        function onChanged() {
            root.reload();
        }

        target: Mixxx.MyTags
    }
}
