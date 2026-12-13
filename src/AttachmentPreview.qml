pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: preview
    required property string account
    required property bool removable
    property int index: 0
    property var files: []
    readonly property var file: files[index] || ({})
    // Keep an explicit choice scoped to this attachment. A missing original
    // starts on the verified copy, even when reached with the arrow keys.
    property bool switched: false
    readonly property bool serverCopy: !!receipt && (!!file.missingOriginal !== switched)
    readonly property var receipt: file.upload
    function uploadedSource(upload) {
        return "draft-upload:" + upload.hash + ":" + upload.size + ":" + upload.url
    }
    readonly property string source: serverCopy && receipt
        ? uploadedSource(receipt)
        : file.gif?.url || file.source || ""
    readonly property bool video: serverCopy && receipt ? (receipt.mime || "").startsWith("video/") : !!file.video
    readonly property bool photo: visible && !video
    readonly property bool linked: serverCopy || !!file.linked || !!file.gif
    property bool controls: true
    signal removeRequested(var entry)
    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    focus: true
    modal: true
    background: Rectangle { color: "black" }

    function show(items, at) {
        if (!items[at]) return
        // New files can arrive over D-Bus while previewing. Keep the
        // current selection stable until the editor regains focus.
        switched = false
        files = items.slice()
        index = at
        controls = true
        open()
    }
    function step(direction) {
        if (!files[index + direction]) return
        switched = false
        index += direction
        controls = true
    }
    function toggleCopy() {
        if (!receipt) return
        controls = true
        switched = !switched
    }
    function removeCurrent() {
        if (!removable) return
        const entry = file
        close()
        removeRequested(entry)
    }
    onClosed: {
        switched = false
        files = []
        picture.brightness = 100
    }
    component Key: Shortcut { enabled: preview.visible }
    Key { sequence: "Left"; onActivated: preview.step(-1) }
    Key { sequence: "Right"; onActivated: preview.step(1) }
    Shortcut {
        sequence: "B"
        enabled: preview.visible && !!preview.receipt
        autoRepeat: false
        onActivated: preview.toggleCopy()
    }
    Key { sequence: "Delete"; autoRepeat: false; onActivated: preview.removeCurrent() }
    component PhotoKey: Shortcut { enabled: preview.photo }
    PhotoKey { sequence: "Space"; onActivated: preview.controls = !preview.controls }
    PhotoKey { sequence: "0"; onActivated: picture.reset() }
    PhotoKey { sequences: ["+", "="]; onActivated: picture.magnify(picture.zoom * 1.4) }
    PhotoKey { sequence: "-"; onActivated: picture.magnify(picture.zoom / 1.4) }
    PhotoKey { sequence: "H"; onActivated: picture.move(-1, 0) }
    PhotoKey { sequence: "J"; onActivated: picture.move(0, 1) }
    PhotoKey { sequence: "K"; onActivated: picture.move(0, -1) }
    PhotoKey { sequence: "L"; onActivated: picture.move(1, 0) }
    PhotoKey { sequence: "R"; onActivated: picture.retry() }
    GalleryImage {
        id: picture
        anchors.fill: parent
        visible: preview.photo
        available: preview.photo
        localFile: !preview.linked
        url: preview.photo ? preview.source : ""
        onToggleControls: preview.controls = !preview.controls
        onHideControls: preview.controls = false
        onNavigate: direction => preview.step(direction)
    }
    Loader {
        id: movie
        anchors.fill: parent
        anchors.topMargin: 56
        active: preview.visible && preview.video
        source: "DraftVideo.qml"
        property string opened: ""
        readonly property var player: item
        function start() {
            if (!active || !player || !preview.source || opened === preview.source) return
            opened = preview.source
            player.open(preview.account, {source: opened, linked: preview.linked})
        }
        onActiveChanged: if (!active) opened = ""
        onLoaded: start()
    }
    onSourceChanged: if (visible) Qt.callLater(movie.start)
    Label {
        anchors.centerIn: parent
        visible: movie.status === Loader.Error
        text: qsTr("Can't start media player")
        color: "white"
    }
    component Tool: ToolButton {
        required property string hint
        required property string symbol
        icon.source: "qrc:/icons/" + symbol + ".svg"
        icon.color: "white"
        opacity: enabled ? 1 : 0.35
        focusPolicy: Qt.NoFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 350
        implicitWidth: 48
        implicitHeight: 48
    }
    Rectangle {
        width: parent.width
        height: 56
        visible: preview.controls
        color: "#b3000000"
        RowLayout {
            anchors.fill: parent
            spacing: 0
            Tool { hint: qsTr("Close preview"); symbol: "close"; onClicked: preview.close() }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2
                Label {
                    Layout.fillWidth: true
                    text: preview.file.name || ""
                    color: "white"
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
                Label {
                    Layout.fillWidth: true
                    text: preview.receipt ? (preview.serverCopy
                        ? qsTr("Blossom") + " · " + preview.file.details
                        : qsTr("Local file")) : preview.file.host || ""
                    visible: !!text
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                    color: "#dceffb"
                    elide: Text.ElideRight
                }
            }
            Tool {
                visible: !!preview.receipt
                symbol: preview.serverCopy ? "attach" : "link"
                hint: (preview.serverCopy ? qsTr("Show local file") : qsTr("Preview uploaded copy")) + " (B)"
                onClicked: preview.toggleCopy()
            }
            Tool { hint: qsTr("Previous attachment"); symbol: "previous"; visible: preview.files.length > 1
                enabled: preview.index > 0; onClicked: preview.step(-1) }
            Label { text: (preview.index + 1) + " / " + preview.files.length; color: "white"; visible: preview.files.length > 1 }
            Tool { hint: qsTr("Next attachment"); symbol: "next"; visible: preview.files.length > 1
                enabled: preview.index + 1 < preview.files.length; onClicked: preview.step(1) }
            Tool { visible: preview.removable; hint: qsTr("Remove from draft"); symbol: "trash"; onClicked: preview.removeCurrent() }
        }
    }
}
