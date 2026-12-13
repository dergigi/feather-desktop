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
    readonly property bool publicPhoto: photo && linked && !!source
    readonly property bool ready: visible && !more.busy && !apps.visible
    signal notice(string message)
    property bool controls: true
    function publicPictures() {
        const urls = new Set()
        for (const item of files) {
            if (item.video || item.upload?.mime?.startsWith("video/")) continue
            if (item.upload) urls.add(uploadedSource(item.upload))
            else if (item.gif) urls.add(item.gif.url)
            else if (item.linked) urls.add(item.source)
        }
        return Array.from(urls)
    }
    signal removeRequested(var entry)
    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    focus: true
    modal: true
    property int shade: 0
    readonly property color backdrop: photo ? ["#000000", "#ffffff", "#666666"][shade] : "black"
    readonly property color ink: photo && shade === 1 ? "black" : "white"
    background: Rectangle { color: preview.backdrop }

    function contrast() { shade = (shade + 1) % 3; controls = true }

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
    function copyReceipt(upload) {
        if (!upload?.url?.startsWith("https://")) return
        backend.copySelection(upload.url)
        notice(qsTr("Copied"))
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
        more.dismiss()
        apps.close()
        backend.stopAlbumSave()
        switched = false
        files = []
        picture.brightness = 100
        shade = 0
    }
    component Key: Shortcut { enabled: preview.ready }
    Key { sequence: "Left"; onActivated: preview.step(-1) }
    Key { sequence: "Right"; onActivated: preview.step(1) }
    Shortcut {
        sequence: "B"
        enabled: preview.ready && !!preview.receipt
        autoRepeat: false
        onActivated: preview.toggleCopy()
    }
    // Public photos already expose Y through GalleryActions. The receipt
    // also works offline while looking at the original or a video.
    Shortcut {
        sequence: "Y"
        enabled: preview.ready && !preview.publicPhoto && !!preview.receipt?.url
        autoRepeat: false
        onActivated: preview.copyReceipt(preview.receipt)
    }
    Key { sequence: "Delete"; autoRepeat: false; onActivated: preview.removeCurrent() }
    component PhotoKey: Shortcut { enabled: preview.photo && preview.ready }
    PhotoKey { sequence: "Space"; onActivated: preview.controls = !preview.controls }
    PhotoKey { sequence: "D"; onActivated: preview.contrast() }
    PhotoKey { sequence: "Shift+Up"; onActivated: picture.dim(picture.brightness + 10) }
    PhotoKey { sequence: "Shift+Down"; onActivated: picture.dim(picture.brightness - 10) }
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
        available: preview.photo && preview.ready
        Accessible.name: qsTr("Photo %1 of %2").arg(preview.index + 1).arg(preview.files.length)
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
        icon.color: preview.ink
        opacity: enabled ? 1 : 0.35
        focusPolicy: Qt.NoFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 350
        implicitWidth: preview.publicPhoto && preview.width < 500 ? 40 : 48
        implicitHeight: 48
    }
    AppPicker {
        id: apps
        uri: preview.publicPhoto ? "image:" + preview.source : ""
        webLink: ""
        shareTitle: ""
        panel: theme.light ? "#f5fafd" : "#18232b"
        ink: theme.light ? "#10171c" : "#f0f9ff"
        accent: theme.light ? "#2479a9" : "#79c4f2"
        onPrepareFile: backend.openPhoto(preview.source)
        onNotice: message => preview.notice(message)
    }
    GalleryNavigation {
        count: preview.photo && preview.controls ? preview.files.length : 0
        index: preview.index
        ink: preview.ink
        backdrop: preview.backdrop
        onStep: direction => preview.step(direction)
    }
    Rectangle {
        x: 4
        y: 8
        width: parent.width - 8
        height: 48
        radius: 24
        visible: preview.controls
        color: Qt.alpha(preview.backdrop, 0.7)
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
                    color: preview.ink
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
                    color: Qt.alpha(preview.ink, 0.85)
                    elide: Text.ElideRight
                }
            }
            Tool {
                visible: !!preview.receipt
                symbol: preview.serverCopy ? "attach" : "link"
                hint: (preview.serverCopy ? qsTr("Show local file") : qsTr("Preview uploaded copy")) + " (B)"
                onClicked: preview.toggleCopy()
            }
            Tool { hint: qsTr("Switch background") + " (D)"; symbol: "contrast"; visible: preview.photo
                onClicked: preview.contrast() }
            Tool {
                visible: preview.publicPhoto
                enabled: !backend.exporting || backend.albumTotal > 0
                symbol: backend.albumTotal ? "close" : "save"
                hint: backend.albumTotal ? qsTr("Stop saving images") : qsTr("Save image")
                onClicked: backend.albumTotal ? backend.stopAlbumSave() : backend.savePhoto(preview.source)
            }
            Tool {
                visible: preview.publicPhoto
                enabled: !backend.exporting
                readonly property bool share: Qt.platform.os === "linux"
                symbol: share ? "share" : "copy"
                hint: share ? qsTr("Share image") : qsTr("Copy image file")
                onClicked: share ? apps.show(true) : backend.copyPhoto(preview.source)
            }
            Tool { hint: qsTr("Previous attachment"); symbol: "previous"; visible: preview.video && preview.files.length > 1
                enabled: preview.index > 0; onClicked: preview.step(-1) }
            Label { text: (preview.index + 1) + " / " + preview.files.length; color: "white"; visible: preview.video && preview.files.length > 1 }
            Tool { hint: qsTr("Next attachment"); symbol: "next"; visible: preview.video && preview.files.length > 1
                enabled: preview.index + 1 < preview.files.length; onClicked: preview.step(1) }
            Tool {
                visible: preview.publicPhoto
                hint: qsTr("More image actions")
                symbol: "overflow"
                onClicked: more.open()
                GalleryActions {
                    id: more
                    available: preview.publicPhoto && !apps.visible
                    source: preview.source
                    link: preview.serverCopy ? preview.receipt.url : preview.source
                    pictures: preview.publicPhoto ? preview.publicPictures() : []
                    surface: apps.panel
                    onCopied: preview.notice(qsTr("Copied"))
                    onOpenFile: asShare => apps.show(asShare)
                    onReveal: preview.controls = true
                }
            }
            Tool { visible: preview.removable; hint: qsTr("Remove from draft"); symbol: "trash"; onClicked: preview.removeCurrent() }
        }
    }
}
