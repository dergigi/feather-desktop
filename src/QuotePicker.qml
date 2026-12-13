pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as ControlsImpl

Popup {
    id: picker
    required property var row
    required property color panel
    required property color wash
    required property color ink
    required property color muted
    property string owner: ""
    signal chosen(var entry)

    anchors.centerIn: parent
    width: Math.min(460, parent.width - 32)
    height: Math.min(entries.count * 68 + 24, parent.height - 64)
    padding: 12
    modal: true
    Overlay.modal: Rectangle { color: "#80000000" }
    focus: true
    background: Rectangle { radius: 24; color: picker.panel }
    function show() {
        if (!row.quotes?.length) return
        owner = row.id
        open()
        entries.currentIndex = 0
        entries.positionViewAtBeginning()
    }
    function choose(index) {
        const card = row.quotes?.[index]
        if (row.id !== owner || !card) return
        close()
        chosen(card)
    }
    onRowChanged: if (visible && (row.id !== owner || !row.quotes?.length)) close()
    contentItem: ListView {
        id: entries
        focus: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationWraps: true
        model: picker.visible && picker.owner === picker.row.id ? picker.row.quotes || [] : []
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            id: option
            required property int index
            required property var modelData
            width: entries.width
            height: 68
            padding: 12
            highlighted: ListView.isCurrentItem
            background: Rectangle {
                radius: 14
                color: option.highlighted || option.hovered ? picker.wash : "transparent"
            }
            readonly property string summary: modelData.articleHint ? modelData.key.split(":").slice(2).join(":") || modelData.key.slice(0, 12)
                : modelData.title || modelData.catalog?.title ||
                modelData.text?.slice(0, 300).trim().replace(/\s+/g, " ") || (modelData.unresolved ? "" : modelData.id.slice(0, 12))
            Accessible.name: modelData.name + " " + summary
            contentItem: RowLayout {
                spacing: 12
                ControlsImpl.IconImage {
                    visible: !!option.modelData.unresolved
                    Layout.preferredWidth: 36; Layout.preferredHeight: 20
                    sourceSize: Qt.size(20, 20)
                    fillMode: Image.PreserveAspectFit
                    color: picker.ink
                    source: option.modelData.articleHint ? "qrc:/icons/article.svg" : "qrc:/icons/chat.svg"
                }
                Avatar { visible: !option.modelData.unresolved; person: option.modelData; Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: option.modelData.name
                        textFormat: Text.PlainText
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        color: picker.ink
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!option.summary
                        text: option.summary
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: picker.muted
                    }
                }
            }
            onClicked: picker.choose(index)
        }
    }
    Shortcut { enabled: picker.visible; sequences: ["J", "Down"]; onActivated: entries.incrementCurrentIndex() }
    Shortcut { enabled: picker.visible; sequences: ["K", "Up"]; onActivated: entries.decrementCurrentIndex() }
    Shortcut { enabled: picker.visible; sequences: ["Return", "Enter", "L"]; onActivated: picker.choose(entries.currentIndex) }
    Shortcut { enabled: picker.visible; sequence: "Escape"; onActivated: picker.close() }
}
