import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Editor for rekordbox-compatible intelligent playlists.
///
/// The rule itself is XML stored in `Playlists.smart_rule`; this dialog only
/// edits the flat all/any rows Paramix supports and lets the sidebar proxy
/// serialize them.
Dialog {
    id: root

    property var sidebarModel: null
    property var targetIndex: null
    property bool creating: true
    property var conditions: []
    property string errorText: ""

    readonly property var propertyOptions: [
        { value: "album", label: qsTr("Album") },
        { value: "albumArtist", label: qsTr("Album artist") },
        { value: "artist", label: qsTr("Artist") },
        { value: "bpm", label: qsTr("BPM") },
        { value: "grouping", label: qsTr("Color") },
        { value: "comments", label: qsTr("Comments") },
        { value: "producer", label: qsTr("Composer") },
        { value: "stockDate", label: qsTr("Date Added") },
        { value: "counter", label: qsTr("DJ play count") },
        { value: "fileName", label: qsTr("File name") },
        { value: "genre", label: qsTr("Genre") },
        { value: "key", label: qsTr("Key") },
        { value: "name", label: qsTr("Track Title") },
        { value: "rating", label: qsTr("Rating") },
        { value: "duration", label: qsTr("Time") },
        { value: "year", label: qsTr("Year") }
    ]
    readonly property var operatorOptions: [
        { value: "1", label: "=" },
        { value: "2", label: "≠" },
        { value: "3", label: ">" },
        { value: "4", label: "<" },
        { value: "5", label: qsTr("is in the range") },
        { value: "6", label: qsTr("is in the last") },
        { value: "7", label: qsTr("is not in the last") },
        { value: "8", label: qsTr("contains") },
        { value: "9", label: qsTr("does not contain") },
        { value: "10", label: qsTr("starts with") },
        { value: "11", label: qsTr("ends with") }
    ]

    function openFor(index, isCreating) {
        targetIndex = index;
        creating = isCreating;
        errorText = "";
        const data = sidebarModel ? sidebarModel.smartPlaylistEditorData(index, isCreating) : null;
        if (!data || !data.conditions) {
            return;
        }
        nameField.text = data.name ?? "";
        logicBox.currentIndex = (data.logic === "any") ? 1 : 0;
        conditions = data.conditions.slice();
        open();
    }
    function addCondition() {
        const next = conditions.slice();
        next.push({ property: "artist", op: "1", left: "", right: "", unit: "" });
        conditions = next;
    }
    function removeCondition(at) {
        const next = conditions.slice();
        next.splice(at, 1);
        conditions = next;
    }
    function save() {
        if (!sidebarModel) {
            return;
        }
        const ok = sidebarModel.saveSmartPlaylist(targetIndex, creating,
                nameField.text, logicBox.currentIndex === 1 ? "any" : "all",
                conditions);
        if (ok) {
            close();
        } else {
            errorText = qsTr("Enter a unique name and at least one condition.");
        }
    }

    parent: Overlay.overlay
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    closePolicy: Popup.CloseOnEscape
    modal: true
    padding: Theme.space3
    title: creating ? qsTr("Create New Intelligent Playlist") : qsTr("Edit the Intelligent Playlist")
    width: Math.min(720, Overlay.overlay ? Overlay.overlay.width - 48 : 720)

    background: Rectangle {
        border.color: Theme.borderStrong
        border.width: 1
        color: Theme.surface2
        radius: Theme.radiusMd
    }
    contentItem: ColumnLayout {
        spacing: Theme.space2

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space2

            Label {
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                text: qsTr("List name")
            }
            TextField {
                id: nameField

                Layout.fillWidth: true
                font.family: Theme.fontFamily
                placeholderText: qsTr("New Intelligent Playlist")
                selectByMouse: true
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space2

            Label {
                color: Theme.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                text: qsTr("Match")
            }
            ComboBox {
                id: logicBox

                Layout.preferredWidth: 150
                model: [qsTr("all of the following"), qsTr("any of the following")]
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Add condition")
                onClicked: root.addCondition()
            }
        }
        Label {
            Layout.fillWidth: true
            color: Theme.textSecondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            text: qsTr("Match the following condition:")
            visible: root.conditions.length > 0
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.space1

            Repeater {
                model: root.conditions

                RowLayout {
                    id: conditionRow

                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space1

                    ComboBox {
                        Layout.preferredWidth: 160
                        model: root.propertyOptions
                        textRole: "label"
                        valueRole: "value"
                        currentIndex: {
                            for (let i = 0; i < model.length; ++i) {
                                if (model[i].value === conditionRow.modelData.property)
                                    return i;
                            }
                            return 0;
                        }
                        onActivated: conditionRow.modelData.property = currentValue
                    }
                    ComboBox {
                        Layout.preferredWidth: 150
                        model: root.operatorOptions
                        textRole: "label"
                        valueRole: "value"
                        currentIndex: {
                            for (let i = 0; i < model.length; ++i) {
                                if (model[i].value === conditionRow.modelData.op)
                                    return i;
                            }
                            return 0;
                        }
                        onActivated: conditionRow.modelData.op = currentValue
                    }
                    TextField {
                        Layout.fillWidth: true
                        font.family: Theme.fontFamily
                        placeholderText: conditionRow.modelData.op === "6" || conditionRow.modelData.op === "7"
                                         ? qsTr("Number") : qsTr("Value")
                        text: conditionRow.modelData.left ?? ""
                        onTextEdited: conditionRow.modelData.left = text
                    }
                    TextField {
                        Layout.fillWidth: true
                        font.family: Theme.fontFamily
                        placeholderText: qsTr("Upper value")
                        text: conditionRow.modelData.right ?? ""
                        visible: conditionRow.modelData.op === "5"
                        onTextEdited: conditionRow.modelData.right = text
                    }
                    ComboBox {
                        Layout.preferredWidth: 100
                        model: [qsTr("day(s)"), qsTr("month(s)")]
                        visible: conditionRow.modelData.op === "6" || conditionRow.modelData.op === "7"
                        currentIndex: conditionRow.modelData.unit === "month" ? 1 : 0
                        onActivated: conditionRow.modelData.unit = currentIndex === 1 ? "month" : "day"
                    }
                    Button {
                        text: "−"
                        onClicked: root.removeCondition(conditionRow.index)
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

            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Cancel")
                onClicked: root.close()
            }
            Button {
                text: qsTr("OK")
                onClicked: root.save()
            }
        }
    }
}
