pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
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
        current = pictures[index]
        note = backend.findNote(key)
        if (!visible) {
            canvas.reset()
            open()
        }
    }
    function refreshGrid() {
        // Keep the album we opened. New arrivals belong in the grid, and
        // a removed or hidden tile must disappear from navigation and Save All.
        const key = gridKeys[index]
        const grid = backend.gridAlbum()
        const live = new Map()
        for (let i = 0; i < grid.keys.length; ++i) live.set(grid.keys[i], grid.photos[i])
        if (!key || live.get(key) !== current) { close(); return }
        const keys = [], urls = []
        for (let i = 0; i < gridKeys.length; ++i) {
            if (live.get(gridKeys[i]) !== pictures[i]) continue
            keys.push(gridKeys[i])
            urls.push(pictures[i])
        }
        if (keys.length !== gridKeys.length) {
            more.dismiss()
            gridKeys = keys
            pictures = urls
            index = keys.indexOf(key)
        }
        note = backend.findNote(key)
    }
    property int index: 0
    property bool controls: true
    onAboutToShow: controls = true
    property bool showDescription: false
    readonly property string description: note.mediaInfo?.[current]?.alt || ""
    function toggleDescription() {
        showDescription = !controls || !showDescription
        controls = true
    }
    property int shade: 0
    readonly property color backdrop: ["#000000", "#ffffff", "#666666"][shade]
    readonly property color ink: shade === 1 ? "black" : "white"
    readonly property color surface: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property color tint: theme.light ? "#293945" : "#dceffb"
    property bool covered: false
    readonly property bool ready: visible && !covered && !more.busy
    // Updating the album and index separately must never load an intermediate
    // URL and reset the zoom on the photo currently being read.
    property string current: ""
    signal action(string command, var note)
    signal moved(int photoIndex)
    function show(row, at, images = row.photos) {
        gridKeys = []
        note = row
        pictures = images || []
        if (!pictures.length) return
        index = Math.max(0, Math.min(at, pictures.length - 1))
        current = pictures[index]
        canvas.reset()
        open()
    }
    function step(delta) {
        if (index + delta < 0 || index + delta >= pictures.length) return
        index += delta
        current = pictures[index]
        if (gridKeys.length) {
            const position = backend.photoIndex(gridKeys[index])
            if (position < 0) { close(); return }
            note = backend.findNote(gridKeys[index])
            moved(position)
        }
        canvas.reset()
    }
    function navigate(dx, dy) {
        if (canvas.zoom > 1) canvas.move(dx, dy)
        else step(dx || dy)
    }
    function toggle() { controls = !controls }
    function contrast() { shade = (shade + 1) % 3 }
    signal copied()
    signal openFile(bool asShare)
    onCurrentChanged: backend.cancelPhotoLink()
    onAboutToHide: backend.cancelPhotoLink()
    onClosed: {
        backend.stopAlbumSave()
        more.dismiss()
        showDescription = false
        gridKeys = []
        pictures = []
        current = ""
        note = ({})
        canvas.reset()
        canvas.brightness = 100
    }
    Connections {
        target: backend
        function onExportingChanged() { if (backend.exporting && album.visible) album.controls = true }
    }
    background: Rectangle { color: album.backdrop }
    signal showCommands()
    Shortcut { sequences: ["?", "Ctrl+K"]; autoRepeat: false; enabled: album.ready; onActivated: album.showCommands() }
    component Key: CommandKey { command: "gallery:" + (sequence || sequences[0]); enabled: album.ready }
    Key { applicable: album.index > 0; sequences: ["Left", "Shift+N"]; onActivated: album.step(-1) }
    Key { applicable: album.index + 1 < album.pictures.length; sequences: ["Right", "N"]; onActivated: album.step(1) }
    Key { sequence: "F"; autoRepeat: false; onActivated: album.close() }
    Key { sequence: "Space"; onActivated: album.toggle() }
    Key { sequence: "A"; enabled: album.ready && !!album.description; onActivated: album.toggleDescription() }
    Key { sequence: "PgUp"; enabled: album.ready && captionView.visible; onActivated: captionView.scroll(-1) }
    Key { sequence: "PgDown"; enabled: album.ready && captionView.visible; onActivated: captionView.scroll(1) }
    Key { sequence: "D"; onActivated: album.contrast() }
    Key { sequence: "0"; onActivated: canvas.reset() }
    Key { sequences: ["+", "="]; onActivated: canvas.magnify(canvas.zoom * 1.4) }
    Key { sequence: "-"; onActivated: canvas.magnify(canvas.zoom / 1.4) }
    Key {
        sequence: "H"
        command: canvas.zoom > 1 ? "gallery:H" : "gallery:previous"
        applicable: canvas.zoom > 1 || album.index > 0
        onActivated: album.navigate(-1, 0)
    }
    Key {
        sequence: "J"
        command: canvas.zoom > 1 ? "gallery:J" : "gallery:next"
        applicable: canvas.zoom > 1 || album.index + 1 < album.pictures.length
        onActivated: album.navigate(0, 1)
    }
    Key { sequence: "K"; applicable: canvas.zoom > 1; onActivated: album.navigate(0, -1) }
    Key { sequence: "L"; applicable: canvas.zoom > 1; onActivated: album.navigate(1, 0) }
    Key { sequence: "Shift+Up"; onActivated: canvas.dim(canvas.brightness + 10) }
    Key { sequence: "Shift+Down"; onActivated: canvas.dim(canvas.brightness - 10) }
    Key { applicable: canvas.failed; sequence: "R"; onActivated: canvas.retry() }
    Key { sequence: "P"; enabled: album.ready && !!album.note.author; onActivated: album.action("profile", album.note) }
    CommandKey { sequence: "Shift+Z"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.session.zapMenu(album.note, galleryBolt) }
    CommandKey { sequence: "Ctrl+Shift+Z"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("chooseZap", album.note) }
    CommandKey { sequence: "Z"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("zap", album.note) }
    CommandKey { sequence: ";"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.session.reactionMenu(album.note) }
    CommandKey { sequences: ["Shift+V", "Ctrl+Shift+V"]; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("emoji", album.note) }
    CommandKey { sequence: "V"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("react", album.note) }
    CommandKey { command: "gallery:Return"; sequence: "Return"; enabled: album.ready && !!album.note.id; onActivated: album.action("thread", album.note) }

    GalleryImage {
        id: canvas
        anchors.fill: parent
        url: album.visible ? album.current : ""
        available: album.ready
        Accessible.name: album.description || qsTr("Photo %1 of %2").arg(album.index + 1).arg(album.pictures.length)
        onToggleControls: album.toggle()
        onNavigate: direction => album.step(direction)
    }

    component Tool: ToolButton {
        id: tool
        required property string symbol
        required property string hint
        property bool social: false
        icon.source: "qrc:/icons/" + symbol + ".svg"
        icon.width: 22
        icon.height: 22
        icon.color: social ? album.tint : album.ink
        implicitWidth: social ? 56 : 48
        implicitHeight: implicitWidth
        Accessible.name: hint
        ToolTip.visible: hovered
        ToolTip.text: hint
        ToolTip.delay: 350
        background: Rectangle {
            radius: width / 2
            color: tool.social ? album.surface : tool.hovered ? Qt.alpha(album.ink, 0.13) : "transparent"
            border.width: tool.visualFocus ? 2 : 0
            border.color: theme.light ? "#2479a9" : "#79c4f2"
        }
    }

    component NoteTool: Tool {
        social: true
        property string pressedNote: ""
        signal activate()
        onPressed: pressedNote = album.note.id || ""
        onPressAndHold: pressedNote = ""
        onClicked: if (pressedNote && pressedNote === album.note.id) activate()
    }

    component Bar: Rectangle {
        radius: 28
        height: 48
        color: Qt.alpha(album.backdrop, 0.55)
    }
    Item {
        id: chrome
        anchors.fill: parent
        opacity: album.controls ? 1 : 0
        visible: opacity > 0
        enabled: album.controls
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Bar {
            x: 4
            y: 8 - (1 - chrome.opacity) * 56
            width: parent.width - 8
            RowLayout {
                anchors.fill: parent
                spacing: 0
                Tool { symbol: "close"; hint: qsTr("Close"); onClicked: album.close() }
                Tool {
                    visible: !!album.note.author
                    symbol: "person"
                    icon.source: ""
                    hint: qsTr("Open %1’s profile").arg(album.note.name || "")
                    onClicked: album.action("profile", album.note)
                    Rectangle {
                        anchors.centerIn: parent
                        width: 36; height: 36; radius: 18
                        color: album.surface
                        Label {
                            anchors.centerIn: parent
                            text: (album.note.name || "?").slice(0, 1)
                            textFormat: Text.PlainText
                            color: album.tint
                        }
                        AvatarPicture { url: album.note.avatar || "" }
                    }
                }
                Item { Layout.fillWidth: true }
                BusyIndicator {
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    running: backend.exporting && !backend.albumTotal
                    visible: running
                }
                Tool {
                    visible: backend.albumTotal > 0
                    symbol: "close"
                    hint: qsTr("Stop saving images")
                    text: backend.albumPosition + "/" + backend.albumTotal
                    display: AbstractButton.TextBesideIcon
                    Material.foreground: album.ink
                    implicitWidth: Math.max(72, contentItem.implicitWidth + 12)
                    onClicked: backend.stopAlbumSave()
                }
                Tool { symbol: "contrast"; hint: qsTr("Switch background"); onClicked: album.contrast() }
                Tool {
                    symbol: "save"; hint: qsTr("Save image")
                    enabled: !backend.exporting
                    onClicked: backend.savePhoto(album.current)
                }
                Tool {
                    readonly property bool share: Qt.platform.os === "linux"
                    symbol: share ? "share" : "copy"
                    hint: share ? qsTr("Share image") + "  Ctrl+Shift+S" : qsTr("Copy image file")
                    enabled: !backend.exporting
                    onClicked: share ? album.openFile(true) : backend.copyPhoto(album.current)
                }
                Tool {
                    id: overflow
                    symbol: "overflow"; hint: qsTr("More image actions")
                    onClicked: more.open()
                    GalleryActions {
                        id: more
                        available: album.visible && !album.covered
                        source: album.current
                        pictures: album.pictures
                        surface: album.surface
                        hasDescription: !!album.description
                        showingDescription: album.showDescription
                        onToggleDescription: album.toggleDescription()
                        onCopied: album.copied()
                        onOpenFile: asShare => album.openFile(asShare)
                        onReveal: album.controls = true
                    }
                }
            }
        }
        GalleryNavigation {
            anchors.bottomMargin: 8 - (1 - chrome.opacity) * 56
            count: album.pictures.length
            index: album.index
            ink: album.ink
            backdrop: album.backdrop
            onStep: direction => album.step(direction)
        }
        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: album.pictures.length > 1 ? 72 : 16
            visible: album.showDescription && !!album.description
            width: Math.min(540, Math.max(0, parent.width - (album.note.id ? 96 : 32)))
            height: Math.min(caption.implicitHeight + 28, parent.height * 0.4)
            radius: 16
            color: Qt.alpha(album.backdrop, 0.88)
            Flickable {
                id: captionView
                function scroll(direction) {
                    const next = contentY + direction * height * 0.9
                    contentY = Math.max(0, Math.min(next, contentHeight - height))
                }
                anchors.fill: parent
                anchors.margins: 14
                contentHeight: caption.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Label {
                    id: caption
                    width: parent.width
                    color: album.ink
                    text: album.description
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    Accessible.ignored: true
                    onTextChanged: captionView.contentY = 0
                }
            }
        }
        Column {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: (album.pictures.length > 1 ? 72 : 16) - (1 - chrome.opacity) * 56
            visible: !!album.note.id
            spacing: 12
            NoteTool {
                opacity: album.session.wallet ? 1 : 0.38
                symbol: "bolt"
                icon.source: ""
                hint: album.session.wallet ? galleryBolt.label : qsTr("Connect wallet")
                onActivate: album.action("zap", album.note)
                RightClick { targetId: album.note.id || ""; onTriggered: album.session.zapMenu(album.note, galleryBolt) }
                ZapBolt {
                    id: galleryBolt
                    anchors.centerIn: parent
                    session: album.session
                    note: album.note
                    tint: album.tint
                    foreground: album.ready && album.controls
                }
            }
            NoteTool {
                id: heartButton
                symbol: "heart"
                icon.source: albumReaction.note.ownReaction ? "" : "qrc:/icons/heart.svg"
                hint: (albumReaction.note.ownReaction ? qsTr("Undo reaction") : qsTr("Quick like · 🧡")) + " (V) · " + qsTr("Right-click to choose a reaction")
                onActivate: album.action("react", album.note)
                RightClick { targetId: album.note.id || ""; onTriggered: album.session.reactionMenu(album.note, heartButton) }
                OwnReaction {
                    id: albumReaction
                    anchors.centerIn: parent
                    session: album.session
                    targetId: album.note.id || ""
                    note: album.session.reactionPreview(album.note)
                }
            }
            Tool { social: true; symbol: "chat"; hint: qsTr("Open thread"); onClicked: album.action("thread", album.note) }
        }
    }
}
