pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: picker
    required property string uri
    required property color ink
    required property color accent
    required property color panel
    signal notice(string message)
    readonly property bool media: uri.startsWith("image:") || uri.startsWith("video:")
    signal prepareFile()
    property var entries: []
    property string requested: ""
    function show() {
        if (!uri || requested) return
        if (Qt.platform.os === "linux") requested = uri
        if (media) prepareFile()
        else incomingMedia.chooseApp(uri)
    }
    function choose(index) {
        const app = entries[index]
        if (!app || !uri || requested !== uri) return
        incomingMedia.openApp(uri, app.id)
        close()
    }
    onUriChanged: {
        if (requested) incomingMedia.dismissFile()
        requested = ""
        close()
    }
    Connections {
        target: incomingMedia
        function onApplicationsFound(link, apps) {
            if (link !== picker.requested || link !== picker.uri) return
            if (!apps.length) {
                picker.requested = ""
                if (picker.media) incomingMedia.dismissFile()
                picker.notice(picker.media ? qsTr("Can’t open this file in another app. Try copying it instead.")
                                           : qsTr("No other Nostr app is installed."))
                return
            }
            picker.entries = apps
            picker.open()
        }
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(420, parent.width - 32)
    height: Math.min(476, 80 + entries.length * 52, parent.height - 32)
    modal: true
    focus: true
    padding: 18
    background: Rectangle { radius: 22; color: picker.panel }
    Overlay.modal: Rectangle { color: "#85000000" }
    onOpened: { choices.currentIndex = 0; choices.positionViewAtBeginning(); choices.forceActiveFocus() }
    onClosed: {
        incomingMedia.dismissFile()
        entries = []
        requested = ""
    }
    contentItem: ColumnLayout {
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: picker.media ? qsTr("Open file in another app") : qsTr("Open in another Nostr app")
            color: picker.ink
            font.weight: Font.DemiBold
            padding: 6
        }
        ListView {
            id: choices
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: picker.entries
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: event => {
                if (event.key === Qt.Key_J) incrementCurrentIndex()
                else if (event.key === Qt.Key_K) decrementCurrentIndex()
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) picker.choose(currentIndex)
                else return
                event.accepted = true
            }
            delegate: ItemDelegate {
                id: choice
                required property int index
                required property var modelData
                width: choices.width - 8
                height: 52
                padding: 12
                highlighted: ListView.isCurrentItem
                Accessible.name: modelData.name
                onClicked: picker.choose(index)
                background: Rectangle {
                    radius: 12
                    color: picker.accent
                    opacity: choice.highlighted ? 0.16 : choice.hovered ? 0.08 : 0
                }
                contentItem: Label {
                    text: choice.modelData.name
                    textFormat: Text.PlainText
                    color: picker.ink
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
