import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Popup {
    id: album
    required property Account session
    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    modal: true
    focus: true
    padding: 0
    property var pictures: []
    property var note: ({})
    property var gridKeys: []
    function showGrid(key) {
        const grid = backend.gridAlbum()
        const at = grid.keys.indexOf(key)
        if (at < 0) { close(); return }
        gridKeys = grid.keys
        pictures = grid.photos
        index = at
        note = backend.findNote(key)
        if (!visible) {
            zoom = 1
            controls = false
            open()
        }
    }
    function refreshGrid() {
        const key = gridKeys[index]
        if (key) showGrid(key)
    }
    property int index: 0
    property bool controls: false
    property bool light: false
    property bool covered: false
    property real zoom: 1
    readonly property bool ready: visible && !covered
    readonly property string current: pictures[index] || ""
    signal action(string command, var note)
    signal moved(int photoIndex)
    function show(row, at, images = row.photos) {
        gridKeys = []
        note = row
        pictures = images || []
        if (!pictures.length) return
        index = Math.max(0, Math.min(at, pictures.length - 1))
        zoom = 1
        controls = false
        open()
    }
    function step(delta) {
        if (index + delta < 0 || index + delta >= pictures.length) return
        index += delta
        if (gridKeys.length) {
            note = backend.findNote(gridKeys[index])
            moved(index)
        }
        zoom = 1
        reveal()
    }
    function reveal() { controls = true; hide.restart() }
    onClosed: { gridKeys = []; pictures = []; note = ({}); zoom = 1 }
    onCoveredChanged: if (!covered) reveal()
    background: Rectangle { color: album.light ? "white" : "black" }
    Timer {
        id: hide
        interval: 3000
        onTriggered: if (!album.covered && !galleryBolt.pending) album.controls = false
    }
    Shortcut { sequence: "Left"; enabled: album.ready; onActivated: album.step(-1) }
    Shortcut { sequence: "Right"; enabled: album.ready; onActivated: album.step(1) }
    Shortcut { sequence: "Space"; enabled: album.ready; onActivated: album.controls ? album.controls = false : album.reveal() }
    Shortcut { sequence: "D"; enabled: album.ready; onActivated: album.light = !album.light }
    Shortcut { sequence: "0"; enabled: album.ready; onActivated: album.zoom = 1 }
    Shortcut { sequence: "+"; enabled: album.ready; onActivated: album.zoom = Math.min(6, album.zoom * 1.4) }
    Shortcut { sequence: "-"; enabled: album.ready; onActivated: album.zoom = Math.max(1, album.zoom / 1.4) }
    Shortcut { sequence: "Y"; enabled: album.ready; onActivated: streamCache.copy(album.current) }
    Shortcut { sequence: "S"; enabled: album.ready; onActivated: backend.savePhoto(album.current) }
    Shortcut { sequence: "Z"; enabled: album.ready && !!album.note.id; onActivated: album.action("zap", album.note) }
    Shortcut { sequence: "Shift+V"; enabled: album.ready && !!album.note.id; onActivated: album.action("emoji", album.note) }
    Shortcut { sequence: "V"; enabled: album.ready && !!album.note.id; onActivated: album.action("react", album.note) }
    Shortcut { sequence: "Return"; enabled: album.ready && !!album.note.id; onActivated: album.action("thread", album.note) }

    Flickable {
        id: canvas
        anchors.fill: parent
        clip: true
        contentWidth: width * album.zoom
        contentHeight: height * album.zoom
        boundsBehavior: Flickable.StopAtBounds
        onContentWidthChanged: contentX = (contentWidth - width) / 2
        onContentHeightChanged: contentY = (contentHeight - height) / 2
        Item {
            width: canvas.contentWidth
            height: canvas.contentHeight
            Image {
                id: galleryPoster
                anchors.fill: parent
                source: album.visible ? backend.imageSource(album.current) : ""
                asynchronous: true
                sourceSize: Qt.size(4096,4096)
                fillMode: Image.PreserveAspectFit
                visible: !animation.ready
            }
            GifOverlay {
                id: animation
                poster: galleryPoster
                playing: album.ready
            }
            TapHandler {
                onSingleTapped: album.controls ? album.controls = false : album.reveal()
                onDoubleTapped: album.zoom = album.zoom > 1 ? 1 : 2.5
            }
            WheelHandler {
                onWheel: event => album.zoom = Math.max(1, Math.min(6, album.zoom * (event.angleDelta.y > 0 ? 1.15 : 0.87)))
            }
            PinchHandler {
                target: null
                property real start: 1
                onActiveChanged: if (active) start = album.zoom
                onActiveScaleChanged: album.zoom = Math.max(1, Math.min(6, start * activeScale))
            }
        }
    }
    component Tool: ToolButton {
        required property string symbol
        required property string hint
        icon.source: "qrc:/icons/" + symbol + ".svg"
        icon.width: 22
        icon.height: 22
        icon.color: "white"
        width: 48; height: 48
        Accessible.name: hint
        ToolTip.visible: hovered
        ToolTip.text: hint
        ToolTip.delay: 350
        onHoveredChanged: if (hovered) album.reveal()
        background: Rectangle { radius: 24; color: "#bd162932" }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 18
        opacity: album.controls ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 130 } }
        Tool { symbol: "close"; hint: qsTr("Close"); onClicked: album.close() }
        Row {
            anchors.right: parent.right
            spacing: 8
            Tool { symbol: "contrast"; hint: qsTr("Switch background"); onClicked: album.light = !album.light }
            Tool { symbol: "save"; hint: qsTr("Save image"); onClicked: backend.savePhoto(album.current) }
            Tool { symbol: "copy"; hint: qsTr("Copy image link"); onClicked: streamCache.copy(album.current) }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            visible: album.pictures.length > 1
            spacing: 12
            Tool { symbol: "previous"; hint: qsTr("Previous image"); enabled: album.index > 0; onClicked: album.step(-1) }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: (album.index + 1) + " / " + album.pictures.length
                color: "white"; padding: 8
                background: Rectangle { color: "#bd162932"; radius: 10 }
            }
            Tool { symbol: "next"; hint: qsTr("Next image"); enabled: album.index < album.pictures.length - 1; onClicked: album.step(1) }
        }
        Column {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            visible: !!album.note.id
            spacing: 10
            Tool {
                symbol: "bolt"
                icon.source: ""
                hint: galleryBolt.label
                onClicked: album.action("zap", album.note)
                ZapBolt {
                    id: galleryBolt
                    anchors.centerIn: parent
                    session: album.session
                    note: album.note
                    tint: "white"
                    foreground: album.ready && album.controls
                    onPendingChanged: if (!pending && album.ready && album.controls) hide.restart()
                }
            }
            Tool {
                symbol: "heart"
                icon.source: albumReaction.note.ownReaction ? "" : "qrc:/icons/heart.svg"
                hint: albumReaction.note.ownReaction ? qsTr("Undo reaction") : qsTr("React")
                onClicked: album.action("react", album.note)
                onPressAndHold: album.action("emoji", album.note)
                OwnReaction {
                    id: albumReaction
                    anchors.centerIn: parent
                    session: album.session
                    targetId: album.note.id || ""
                    note: album.session.reactionPreview(album.note)
                }
            }
            Tool { symbol: "chat"; hint: qsTr("Open thread"); onClicked: album.action("thread", album.note) }
        }
    }
}
