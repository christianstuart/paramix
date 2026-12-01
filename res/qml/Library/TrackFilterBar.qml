import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls 2.15
import QtQuick.Layouts
import "../Theme"

/// Compact track filter above the browser list: BPM range, key, rating,
/// color and My Tags. The picks are compiled by the track-list model into one
/// extra SQL predicate; nothing here scans rows.
Item {
    id: root

    property var trackList: null
    property var selectedTagIds: []

    function hasActiveFilter() {
        return bpmMin.text.length > 0 || bpmMax.text.length > 0 ||
                keyBox.currentIndex > 0 || ratingBox.currentIndex > 0 ||
                colorBox.currentIndex > 0 || root.selectedTagIds.length > 0;
    }
    onTrackListChanged: Qt.callLater(function() {
        if (root.trackList && hasActiveFilter())
            root.apply();
    })
    function apply() {
        if (!root.trackList)
            return;
        root.trackList.applyTrackFilter(Number(bpmMin.text) || 0,
                Number(bpmMax.text) || 0,
                keyBox.currentIndex === 0 ? "" : keyBox.currentText,
                ratingBox.currentIndex,
                colorBox.currentIndex === 0 ? -1 : colorValues[colorBox.currentIndex].value,
                root.selectedTagIds);
    }
    function reset() {
        bpmMin.text = "";
        bpmMax.text = "";
        keyBox.currentIndex = 0;
        ratingBox.currentIndex = 0;
        colorBox.currentIndex = 0;
        root.selectedTagIds = [];
        if (root.trackList)
            root.trackList.clearTrackFilter();
    }
    function toggleTag(tagId) {
        const next = root.selectedTagIds.slice();
        const at = next.indexOf(tagId);
        if (at >= 0)
            next.splice(at, 1);
        else
            next.push(tagId);
        root.selectedTagIds = next;
    }

    readonly property var colorValues: [
        { value: -1, label: qsTr("Any") },
        { value: 1, label: qsTr("Pink") },
        { value: 2, label: qsTr("Red") },
        { value: 3, label: qsTr("Orange") },
        { value: 4, label: qsTr("Yellow") },
        { value: 5, label: qsTr("Green") },
        { value: 6, label: qsTr("Aqua") },
        { value: 7, label: qsTr("Blue") },
        { value: 8, label: qsTr("Purple") },
        { value: 0, label: qsTr("No Color") }
    ]

    implicitHeight: 36

    Rectangle {
        anchors.fill: parent
        color: Theme.surface1
    }
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        color: Theme.border
        height: 1
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.space2
        anchors.rightMargin: Theme.space2
        spacing: Theme.space1

        Label {
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: qsTr("FILTER")
        }
        TextField {
            id: bpmMin

            Layout.preferredWidth: 58
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            placeholderText: qsTr("BPM")
            validator: DoubleValidator { bottom: 0; top: 999 }
        }
        Label {
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: "–"
        }
        TextField {
            id: bpmMax

            Layout.preferredWidth: 58
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            placeholderText: qsTr("max")
            validator: DoubleValidator { bottom: 0; top: 999 }
        }
        ComboBox {
            id: keyBox

            Layout.preferredWidth: 110
            model: [qsTr("Any key")].concat(Mixxx.Library.availableKeys())
            font.pixelSize: Theme.fontSizeSm
        }
        ComboBox {
            id: ratingBox

            Layout.preferredWidth: 92
            model: [qsTr("Any rating"), "1★+", "2★+", "3★+", "4★+", "5★"]
            font.pixelSize: Theme.fontSizeSm
        }
        ComboBox {
            id: colorBox

            Layout.preferredWidth: 110
            model: root.colorValues
            textRole: "label"
            font.pixelSize: Theme.fontSizeSm
        }
        Button {
            Layout.preferredHeight: 26
            font.pixelSize: Theme.fontSizeSm
            text: qsTr("Tags")
            onClicked: tagPopup.open()
        }
        Label {
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: root.selectedTagIds.length > 0
                  ? qsTr("%1 tag(s)").arg(root.selectedTagIds.length) : ""
        }
        Item { Layout.fillWidth: true }
        Button {
            Layout.preferredHeight: 26
            font.pixelSize: Theme.fontSizeSm
            text: qsTr("Reset")
            onClicked: root.reset()
        }
        Button {
            Layout.preferredHeight: 26
            font.pixelSize: Theme.fontSizeSm
            text: qsTr("Apply")
            onClicked: root.apply()
        }
    }
    Popup {
        id: tagPopup

        parent: Overlay.overlay
        x: Math.max(8, root.mapToItem(Overlay.overlay, 0, 0).x + root.width - width)
        y: root.mapToItem(Overlay.overlay, 0, root.height).y + 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        height: Math.min(420, contentColumn.implicitHeight + 2 * padding)
        modal: true
        padding: Theme.space2
        width: 300

        background: Rectangle {
            border.color: Theme.borderStrong
            border.width: 1
            color: Theme.surface2
            radius: Theme.radiusMd
        }
        contentItem: ScrollView {
            clip: true

            ColumnLayout {
                id: contentColumn

                width: parent.width
                spacing: Theme.space1

                Repeater {
                    model: Mixxx.MyTags.categories()

                    ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            color: Theme.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Theme.fontWeightBold
                            text: modelData.name
                        }
                        Repeater {
                            model: modelData.tags

                            CheckBox {
                                required property var modelData
                                font.pixelSize: Theme.fontSizeSm
                                text: modelData.name
                                checked: root.selectedTagIds.indexOf(modelData.id) >= 0
                                onToggled: root.toggleTag(modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
    Connections {
        function onChanged() {
            root.selectedTagIds = root.selectedTagIds.slice();
        }

        target: Mixxx.MyTags
    }
}
