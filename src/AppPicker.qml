pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: picker
    required property string uri
    required property string webLink
    required property string shareTitle
    readonly property bool sharing: requested.startsWith("https:")
    readonly property string current: sharing ? webLink : uri
    property bool sharingFile: false
    readonly property bool imageFile: uri.startsWith("image:")
    property string qr: ""
    signal copyLink()
    required property color ink
    required property color accent
    required property color panel
    signal notice(string message)
    readonly property bool media: uri.startsWith("image:") || uri.startsWith("video:")
    signal prepareFile()
    property var entries: []
    property string requested: ""
    function share() {
        if (!webLink || requested) return
        requested = webLink
        qr = incomingMedia.shareQr(webLink)
        incomingMedia.chooseApp(webLink)
    }
    function show(asShare = false) {
        if (!uri || requested) return
        sharingFile = media && asShare
        if (Qt.platform.os === "linux") requested = uri
        if (media) prepareFile()
        else incomingMedia.chooseApp(uri)
    }
    function choose(index) {
        const app = entries[index]
        if (!app || !current || requested !== current) return
        if (app.action === "copyLink") copyLink()
        else if (app.action) incomingMedia.shareItem(current, app.action)
        else incomingMedia.openApp(current, app.id)
        close()
    }
    onCurrentChanged: {
        if (requested === current) return
        if (requested) incomingMedia.dismissFile()
        requested = ""
        close()
    }
    Connections {
        target: incomingMedia
        function onApplicationsFound(link, apps) {
            if (link !== picker.requested || link !== picker.current) return
            if (picker.sharing) {
                picker.entries = [{action: "copyLink", name: qsTr("Copy share link")}, ...apps.map(app =>
                    app.action ? app : {id: app.id, name: qsTr("Email with %1").arg(app.name)})]
                picker.open()
                return
            }
            if (picker.media) {
                apps = picker.sharingFile ? apps.map(app => {
                    if (app.action === "copyFile") return {action: app.action,
                        name: picker.imageFile ? qsTr("Copy image file") : qsTr("Copy video file")}
                    return app.action ? app : {id: app.id, name: qsTr("Open with %1").arg(app.name)}
                }) : apps.filter(app => !app.action)
            }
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
    readonly property int qrSize: qr && parent.height >= 392 ? Math.min(256, width - 48, parent.height - 272) : 0
    height: Math.min(476 + qrSize, (sharing ? 126 + qrSize : 80) + entries.length * 52, parent.height - 32)
    modal: true
    focus: true
    padding: 18
    background: Rectangle { radius: 22; color: picker.panel }
    Overlay.modal: Rectangle { color: "#85000000" }
    onOpened: { choices.currentIndex = 0; choices.positionViewAtBeginning(); choices.forceActiveFocus() }
    onClosed: {
        incomingMedia.dismissFile()
        sharingFile = false
        qr = ""
        entries = []
        requested = ""
    }
    contentItem: ColumnLayout {
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: picker.sharing ? picker.shareTitle
                : picker.sharingFile ? (picker.imageFile ? qsTr("Share image") : qsTr("Share video"))
                : picker.media ? qsTr("Open file in another app") : qsTr("Open in another Nostr app")
            color: picker.ink
            font.weight: Font.DemiBold
            padding: 6
        }
        Image {
            visible: picker.sharing && picker.qrSize >= 120
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: picker.qrSize
            Layout.preferredHeight: picker.qrSize
            source: picker.qr
            smooth: false
            cache: false
            Accessible.name: picker.webLink
        }
        Label {
            visible: picker.sharing
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: picker.webLink
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 13
            color: picker.ink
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
