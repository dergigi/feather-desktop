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
        note = backend.findNote(key)
        if (!visible) {
            canvas.reset()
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
    property bool showDescription: false
    readonly property string description: note.mediaInfo?.[current]?.alt || ""
    function toggleDescription() {
        showDescription = !controls || !showDescription
        reveal()
    }
    property int shade: 0
    readonly property color backdrop: ["#000000", "#ffffff", "#666666"][shade]
    readonly property color ink: shade === 1 ? "black" : "white"
    readonly property color surface: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property color tint: theme.light ? "#293945" : "#dceffb"
    readonly property bool external: current.startsWith("https://")
    readonly property bool pending: galleryBolt.pending || (!!note.id && session.pending("reaction", note.id))
    readonly property bool paused: (showDescription && !!description) || covered || more.visible || confirm.visible || backend.exporting || pending
    property bool covered: false
    readonly property bool ready: visible && !covered && !more.visible && !confirm.visible
    readonly property string current: pictures[index] || ""
    signal action(string command, var note)
    signal moved(int photoIndex)
    function show(row, at, images = row.photos) {
        gridKeys = []
        note = row
        pictures = images || []
        if (!pictures.length) return
        index = Math.max(0, Math.min(at, pictures.length - 1))
        canvas.reset()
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
        canvas.reset()
        reveal()
    }
    function reveal() { controls = true; hide.restart() }
    function toggle() { if (controls) controls = false; else reveal() }
    function contrast() { shade = (shade + 1) % 3; reveal() }
    function copyLink() { streamCache.copy(current); copied() }
    signal copied()
    signal openFile(bool asShare)
    function saveAll() {
        if (backend.exporting || pictures.length < 2) return
        confirm.urls = pictures.slice()
        confirm.open()
    }
    onClosed: {
        backend.stopAlbumSave()
        more.close()
        confirm.close()
        showDescription = false
        gridKeys = []
        pictures = []
        note = ({})
        canvas.reset()
        canvas.brightness = 100
    }
    Connections {
        target: backend
        function onExportingChanged() { if (backend.exporting && album.visible) album.reveal() }
    }
    onCoveredChanged: if (!covered && visible) reveal()
    onPausedChanged: if (visible && !paused && controls) hide.restart()
    background: Rectangle { color: album.backdrop }
    Timer {
        id: hide
        interval: 3000
        onTriggered: if (!album.paused) album.controls = false
    }
    component Key: Shortcut { enabled: album.ready }
    Key { sequence: "Left"; onActivated: album.step(-1) }
    Key { sequence: "Right"; onActivated: album.step(1) }
    Key { sequence: "Space"; onActivated: album.toggle() }
    Key { sequence: "A"; enabled: album.ready && !!album.description; onActivated: album.toggleDescription() }
    Key { sequence: "PgUp"; enabled: album.ready && captionView.visible; onActivated: captionView.scroll(-1) }
    Key { sequence: "PgDown"; enabled: album.ready && captionView.visible; onActivated: captionView.scroll(1) }
    Key { sequence: "D"; onActivated: album.contrast() }
    Key { sequence: "0"; onActivated: canvas.reset() }
    Key { sequences: ["+", "="]; onActivated: canvas.magnify(canvas.zoom * 1.4) }
    Key { sequence: "-"; onActivated: canvas.magnify(canvas.zoom / 1.4) }
    Key { sequence: "H"; onActivated: canvas.move(-1, 0) }
    Key { sequence: "J"; onActivated: canvas.move(0, 1) }
    Key { sequence: "K"; onActivated: canvas.move(0, -1) }
    Key { sequence: "L"; onActivated: canvas.move(1, 0) }
    Key { sequence: "Shift+Up"; onActivated: canvas.dim(canvas.brightness + 10) }
    Key { sequence: "Shift+Down"; onActivated: canvas.dim(canvas.brightness - 10) }
    Key { sequence: "R"; onActivated: canvas.retry() }
    Key { sequence: "Y"; onActivated: album.copyLink() }
    Key { sequence: "Alt+M"; onActivated: { album.reveal(); more.open() } }
    Key { sequence: "O"; enabled: album.ready && album.external; onActivated: Qt.openUrlExternally(album.current) }
    Key { sequence: "Alt+O"; autoRepeat: false; enabled: Qt.platform.os === "linux" && album.ready && !backend.exporting; onActivated: album.openFile(false) }
    Key { sequence: "Ctrl+Shift+S"; autoRepeat: false; enabled: Qt.platform.os === "linux" && album.ready && !backend.exporting; onActivated: album.openFile(true) }
    Key { sequence: "Ctrl+C"; enabled: album.ready && !backend.exporting; onActivated: backend.copyPhoto(album.current) }
    Key { sequence: "S"; enabled: album.ready && !backend.exporting; onActivated: backend.savePhoto(album.current) }
    Key { sequence: "Shift+S"; onActivated: backend.albumTotal ? backend.stopAlbumSave() : album.saveAll() }
    Key { sequence: "P"; enabled: album.ready && !!album.note.author; onActivated: album.action("profile", album.note) }
    Shortcut { sequence: "Ctrl+Shift+Z"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("chooseZap", album.note) }
    Shortcut { sequence: "Z"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("zap", album.note) }
    Shortcut { sequence: ";"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.session.reactionMenu(album.note) }
    Shortcut { sequence: "Shift+V"; enabled: album.ready && !!album.note.id; onActivated: album.action("emoji", album.note) }
    Shortcut { sequence: "Ctrl+Shift+V"; enabled: album.ready && !!album.note.id; onActivated: album.action("choose", album.note) }
    Shortcut { sequence: "V"; autoRepeat: false; enabled: album.ready && !!album.note.id; onActivated: album.action("react", album.note) }
    Shortcut { sequence: "Return"; enabled: album.ready && !!album.note.id; onActivated: album.action("thread", album.note) }

    GalleryImage {
        id: canvas
        anchors.fill: parent
        url: album.visible ? album.current : ""
        available: album.ready
        Accessible.role: Accessible.Graphic
        Accessible.name: album.description || qsTr("Photo %1 of %2").arg(album.index + 1).arg(album.pictures.length)
        Accessible.description: qsTr("Space for controls, plus and minus to zoom")
        onToggleControls: album.toggle()
        onHideControls: album.controls = false
        onNavigate: direction => { album.step(direction); album.controls = false }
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
        onHoveredChanged: if (hovered) album.reveal()
        onPressedChanged: if (pressed) album.reveal()
        background: Rectangle {
            radius: width / 2
            color: tool.social ? album.surface : tool.hovered ? Qt.alpha(album.ink, 0.13) : "transparent"
            border.width: tool.visualFocus ? 2 : 0
            border.color: theme.light ? "#2479a9" : "#79c4f2"
        }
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
                    Menu {
                        id: more
                        width: 232
                        background: Rectangle { radius: 16; color: album.surface }
                        y: overflow.height
                        x: overflow.width - width
                        MenuItem {
                            text: album.showDescription ? qsTr("Hide description") : qsTr("Show description")
                            enabled: !!album.description
                            icon.source: "qrc:/icons/info.svg"
                            onTriggered: album.toggleDescription()
                        }
                        MenuItem {
                            text: qsTr("Save all images")
                            enabled: album.pictures.length > 1 && !backend.exporting
                            icon.source: "qrc:/icons/save.svg"
                            onTriggered: album.saveAll()
                        }
                        MenuItem {
                            visible: Qt.platform.os === "linux"
                            enabled: !backend.exporting
                            text: qsTr("Open in another app")
                            icon.source: "qrc:/icons/external.svg"
                            onTriggered: album.openFile(false)
                        }
                        MenuItem {
                            text: qsTr("Copy image link")
                            icon.source: "qrc:/icons/link.svg"
                            onTriggered: album.copyLink()
                        }
                        MenuItem {
                            text: qsTr("Open in browser")
                            icon.source: "qrc:/icons/external.svg"
                            enabled: album.external
                            onTriggered: Qt.openUrlExternally(album.current)
                        }
                    }
                }
            }
        }
        Bar {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8 - (1 - chrome.opacity) * 56
            visible: album.pictures.length > 1
            width: navigation.width
            Row {
                id: navigation
                spacing: 16
                Tool { symbol: "previous"; hint: qsTr("Previous image"); enabled: album.index > 0; onClicked: album.step(-1) }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: (album.index + 1) + " / " + album.pictures.length
                    color: album.ink
                }
                Tool { symbol: "next"; hint: qsTr("Next image"); enabled: album.index < album.pictures.length - 1; onClicked: album.step(1) }
            }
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
            Tool {
                social: true
                opacity: album.session.wallet ? 1 : 0.38
                symbol: "bolt"
                icon.source: ""
                hint: album.session.wallet ? galleryBolt.label : qsTr("Connect wallet")
                property string pressedNote: ""
                onPressed: pressedNote = album.note.id
                onClicked: if (pressedNote === album.note.id) album.action("zap", album.note)
                onPressAndHold: if (pressedNote === album.note.id) album.action("chooseZap", album.note)
                RightClick { targetId: album.note.id || ""; onTriggered: album.action("chooseZap", album.note) }
                ZapBolt {
                    id: galleryBolt
                    anchors.centerIn: parent
                    session: album.session
                    note: album.note
                    tint: album.tint
                    foreground: album.ready && album.controls
                }
            }
            Tool {
                social: true
                id: heartButton
                symbol: "heart"
                icon.source: albumReaction.note.ownReaction ? "" : "qrc:/icons/heart.svg"
                hint: (albumReaction.note.ownReaction ? qsTr("Undo reaction") : qsTr("React with 🧡")) + " (V) · " + qsTr("Right-click to choose a reaction")
                onClicked: album.action("react", album.note)
                onPressAndHold: album.session.reactionMenu(album.note, heartButton)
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
    Dialog {
        id: confirm
        implicitHeight: visible ? implicitHeaderHeight + topPadding + implicitContentHeight
            + bottomPadding + implicitFooterHeight + 2 * spacing : 0
        property var urls: []
        anchors.centerIn: parent
        width: Math.min(380, album.width - 32)
        modal: true
        focus: true
        background: Rectangle { radius: 24; color: theme.light ? "#ffffff" : "#10171c" }
        title: qsTr("Save all images?")
        onOpened: standardButton(Dialog.Save).forceActiveFocus()
        Shortcut {
            sequences: ["Return", "Enter"]
            enabled: confirm.visible && confirm.standardButton(Dialog.Save).activeFocus
            onActivated: confirm.accept()
        }
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: Label {
            text: qsTr("Save %1 images to Pictures/Feather? Feather will download any missing images.").arg(confirm.urls.length)
            wrapMode: Text.Wrap
        }
        onAccepted: if (album.visible && !backend.exporting) backend.savePhotos(urls)
        onClosed: urls = []
    }
}
