pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Effects
import QtQuick.Layouts

Popup {
    id: picker
    parent: Overlay.overlay
    width: Math.min(544, parent ? parent.width - 16 : 544)
    height: parent ? Math.min(parent.height - 16, gifSearch.registered ? parent.height * 0.8 : 300) : 0
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? parent.height - height : 0
    modal: true
    focus: true
    padding: 16
    bottomPadding: 8
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        color: theme.light ? "#f5fafd" : "#18232b"
        topLeftRadius: 22
        topRightRadius: 22
    }
    Overlay.modal: Rectangle { color: "#85000000" }
    Material.foreground: ink
    Material.accent: blue
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property bool loading: debounce.running || gifSearch.busy
    readonly property bool motion: Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion
    readonly property var results: gifSearch.results
    property bool chosen: false
    signal picked(var gif)
    signal chooseFile()

    function pick(index) {
        if (chosen || loading || !grid.visible || !results[index]) return
        chosen = true
        const gif = results[index]
        close()
        picked(gif)
    }
    function search(refresh) {
        grid.cancelFlick()
        grid.contentY = 0
        grid.current = 0
        gifSearch.search(field.text, refresh)
    }
    function enterGrid() {
        if (retry.visible) retry.forceActiveFocus()
        else if (!loading && grid.visible && results.length) {
            grid.forceActiveFocus()
            grid.select(grid.firstVisible)
        }
    }
    onAboutToShow: {
        chosen = false
        if (gifSearch.registered) debounce.start()
    }
    onOpened: {
        if (gifSearch.registered) field.forceActiveFocus()
        else localFile.forceActiveFocus()
    }
    onClosed: {
        debounce.stop()
        gifSearch.clear()
        field.clear()
    }
    Timer {
        id: debounce
        interval: 250
        onTriggered: picker.search(false)
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: picker.visible && gifSearch.registered
        onActivated: { field.forceActiveFocus(); field.selectAll() }
    }

    component Tile: ToolButton {
        id: tile
        required property int position
        readonly property var gif: picker.results[position]
        readonly property bool selected: grid.activeFocus && grid.current === position
        property bool failed: false
        // Search results can include a full media URL without a small preview.
        // Never fetch the full attachment while browsing the grid.
        readonly property bool animate: picker.motion && !picker.loading && !failed
            && position < grid.firstVisible + 6 && !!gif?.animated
        readonly property string preview: (animate ? gif?.animated : gif?.still) || ""
        enabled: !!gif && !picker.loading
        padding: 0
        focusPolicy: Qt.NoFocus
        Accessible.name: gif?.title || qsTr("Add GIF")
        Accessible.selected: selected
        onClicked: picker.pick(position)
        background: Rectangle { radius: 12; color: Qt.alpha(picker.blue, 0.1) }
        contentItem: Item {
            Item {
                id: surface
                anchors.fill: parent
                clip: true
                Image {
                    id: thumbnail
                    anchors.fill: parent
                    visible: !animation.ready
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(240, 320)
                    source: tile.preview ? backend.imageSource(tile.preview) : ""
                    readonly property bool broken: status === Image.Error || (status === Image.Ready && implicitWidth < 2)
                    onBrokenChanged: if (broken && tile.animate) tile.failed = true
                }
                GifOverlay {
                    id: animation
                    poster: thumbnail
                    playing: tile.animate
                }
                layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && thumbnail.status === Image.Ready
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: mask
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1
                }
            }
            Rectangle {
                id: mask
                anchors.fill: parent
                radius: 12
                visible: false
                layer.enabled: surface.layer.enabled
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 16
                visible: !!tile.gif && (!tile.preview || thumbnail.broken)
                text: tile.gif?.title || qsTr("GIF")
                textFormat: Text.PlainText
                color: picker.muted
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Rectangle {
                anchors.fill: parent
                visible: tile.selected || tile.hovered
                color: "transparent"
                border.width: 3
                border.color: picker.blue
                radius: 12
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: field
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 48
                maximumLength: 500
                enabled: gifSearch.registered
                Accessible.name: qsTr("Search GIFs")
                leftPadding: 42
                rightPadding: clearButton.visible ? 42 : 12
                selectByMouse: true
                background: Rectangle {
                    radius: height / 2
                    border.color: field.activeFocus ? picker.blue : picker.muted
                    color: "transparent"
                }
                ControlsImpl.IconImage {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 12
                    source: "qrc:/icons/search.svg"
                    sourceSize: Qt.size(20, 20)
                    color: picker.muted
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    x: field.leftPadding
                    visible: !field.text && !field.preeditText
                    text: field.Accessible.name
                    color: picker.muted
                    font: field.font
                }
                ToolButton {
                    id: clearButton
                    visible: !!field.text
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    Accessible.name: qsTr("Clear GIF search")
                    icon.source: "icons/close.svg"
                    icon.color: picker.muted
                    onClicked: { field.clear(); field.forceActiveFocus(); debounce.restart() }
                }
                onTextEdited: debounce.restart()
                Keys.onDownPressed: picker.enterGrid()
                onAccepted: picker.enterGrid()
            }
            ToolButton {
                Accessible.name: qsTr("Close GIF picker")
                icon.source: "icons/close.svg"
                icon.color: picker.ink
                onClicked: picker.close()
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Flickable {
                id: grid
                anchors.fill: parent
                clip: true
                visible: gifSearch.registered && (picker.loading || (!gifSearch.error && picker.results.length > 0))
                opacity: picker.loading ? 0.45 : 1
                activeFocusOnTab: !picker.loading
                Accessible.role: Accessible.List
                Accessible.name: qsTr("%1 GIFs").arg(picker.results.length)
                boundsBehavior: Flickable.StopAtBounds
                contentWidth: width
                contentHeight: layout.height
                ScrollBar.vertical: ScrollBar {}
                property int current: 0
                readonly property real side: (width - 8) / 2
                // Place each result in the shorter column. Only visible slots
                // get controls, image requests or animation players.
                readonly property var layout: {
                    const heights = [0, 0]
                    const slots = []
                    const count = picker.results.length || (picker.loading ? 6 : 0)
                    for (let i = 0; i < count; ++i) {
                        const gif = picker.results[i]
                        const column = heights[0] <= heights[1] ? 0 : 1
                        const ratio = gif ? Math.max(0.75, Math.min(2, gif.width / gif.height)) : 1.2
                        const h = Math.round(side / ratio)
                        slots.push({column, top: heights[column], h})
                        heights[column] += h + 8
                    }
                    return {slots, height: Math.max(0, heights[0] - 8, heights[1] - 8)}
                }
                readonly property int firstVisible: Math.max(0, layout.slots.findIndex(slot => slot.top + slot.h > contentY))
                function ensureSelection() {
                    const slot = layout.slots[current]
                    if (slot && (slot.top >= contentY + height || slot.top + slot.h <= contentY))
                        current = firstVisible
                }
                onActiveFocusChanged: if (activeFocus) ensureSelection()
                onMovementEnded: ensureSelection()
                function select(index) {
                    const slot = layout.slots[index]
                    if (!slot) return
                    current = index
                    cancelFlick()
                    if (slot.top < contentY || slot.h > height) contentY = slot.top
                    else if (slot.top + slot.h > contentY + height) contentY = slot.top + slot.h - height
                }
                function move(dx, dy) {
                    const slots = layout.slots
                    const from = slots[current]
                    if (!from) return
                    let next = -1
                    let distance = Infinity
                    for (let i = 0; i < slots.length; ++i) {
                        const to = slots[i]
                        if (to.column !== from.column + dx || (dy && dy * (i - current) <= 0)) continue
                        const delta = Math.abs(to.top + to.h / 2 - from.top - from.h / 2)
                        if (delta < distance) { next = i; distance = delta }
                    }
                    if (next >= 0) select(next)
                    else if (dy < 0) field.forceActiveFocus()
                }
                Keys.onPressed: event => {
                    if (event.modifiers !== Qt.NoModifier && event.modifiers !== Qt.KeypadModifier) return
                    ensureSelection()
                    switch (event.key) {
                    case Qt.Key_Left: case Qt.Key_H: move(-1, 0); break
                    case Qt.Key_Right: case Qt.Key_L: move(1, 0); break
                    case Qt.Key_Up: case Qt.Key_K: move(0, -1); break
                    case Qt.Key_Down: case Qt.Key_J: move(0, 1); break
                    case Qt.Key_Home: select(0); break
                    case Qt.Key_End: select(picker.results.length - 1); break
                    case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space:
                        if (!event.isAutoRepeat) picker.pick(current)
                        break
                    default: return
                    }
                    event.accepted = true
                }
                Repeater {
                    model: grid.layout.slots.length
                    delegate: Loader {
                        id: slot
                        required property int index
                        readonly property var cell: grid.layout.slots[index]
                        x: (cell?.column || 0) * (grid.side + 8)
                        y: cell?.top || 0
                        width: grid.side
                        height: cell?.h || 0
                        active: picker.visible && Window.active && grid.visible
                            && y < grid.contentY + grid.height && y + height > grid.contentY
                        sourceComponent: Tile { position: slot.index }
                    }
                }
            }
            BusyIndicator {
                anchors.centerIn: parent
                width: 32
                height: 32
                running: picker.loading
            }
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 24
                visible: !picker.loading && !grid.visible
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: picker.muted
                    text: !gifSearch.registered
                        ? qsTr("Search needs a nostr.build API key. Set GIFS_NOSTR_BUILD_API_KEY and reopen Feather.")
                        : gifSearch.error || qsTr("No GIFs found")
                }
                ToolButton {
                    id: retry
                    Layout.alignment: Qt.AlignHCenter
                    visible: gifSearch.retryReady
                    Accessible.name: qsTr("Retry GIF search")
                    icon.source: "icons/sync.svg"
                    icon.color: picker.blue
                    onClicked: { field.forceActiveFocus(); picker.search(true) }
                }
                Button {
                    id: localFile
                    Layout.alignment: Qt.AlignHCenter
                    visible: !gifSearch.registered
                    text: qsTr("Choose a local file")
                    onClicked: { picker.close(); picker.chooseFile() }
                }
            }
        }
        ToolButton {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("GIFs from nostr.build")
            font.pixelSize: 12
            Material.foreground: picker.muted
            onClicked: Qt.openUrlExternally("https://nostr.build")
        }
    }
}
