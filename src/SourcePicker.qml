pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: sheet
    required property color accent
    required property color panel
    required property color ink
    property bool tags: false
    property var entries: []
    signal profile(string key)
    signal topic(string tag)
    function show(items, hashtags) {
        if (!items?.length) return
        if (items.length === 1) {
            if (hashtags) topic(items[0])
            else profile(items[0].author)
            return
        }
        tags = hashtags
        entries = items
        open()
    }
    function choose(index) {
        const item = entries[index]
        if (!item) return
        close()
        if (tags) topic(item)
        else profile(item.author)
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(440, parent ? parent.width - 32 : 440)
    height: Math.min(476, 80 + entries.length * 52, parent ? parent.height - 32 : 476)
    modal: true
    focus: true
    padding: 18
    background: Rectangle { radius: 22; color: sheet.panel }
    Overlay.modal: Rectangle { color: "#85000000" }
    onOpened: { choices.currentIndex = 0; choices.positionViewAtBeginning(); choices.forceActiveFocus() }
    onClosed: entries = []
    contentItem: ColumnLayout {
        Label {
            text: sheet.tags ? qsTr("Matching followed hashtags") : qsTr("Reposted by")
            color: sheet.ink
            font.weight: Font.DemiBold
            padding: 6
        }
        ListView {
            id: choices
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: sheet.entries
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: event => {
                if (event.key === Qt.Key_J) incrementCurrentIndex()
                else if (event.key === Qt.Key_K) decrementCurrentIndex()
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) sheet.choose(currentIndex)
                else return
                event.accepted = true
            }
            delegate: ItemDelegate {
                id: choice
                required property int index
                required property var modelData
                width: choices.width - 8
                height: 52
                padding: 8
                highlighted: ListView.isCurrentItem
                Accessible.name: label.text
                onClicked: sheet.choose(index)
                background: Rectangle {
                    radius: 12
                    color: sheet.accent
                    opacity: choice.highlighted ? 0.16 : choice.hovered ? 0.08 : 0
                }
                contentItem: RowLayout {
                    spacing: 12
                    Avatar {
                        visible: !sheet.tags
                        person: sheet.tags ? ({}) : choice.modelData
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                    }
                    Label {
                        id: label
                        Layout.fillWidth: true
                        text: sheet.tags ? "#" + choice.modelData : choice.modelData.name || ""
                        textFormat: Text.PlainText
                        color: sheet.tags ? sheet.accent : sheet.ink
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
