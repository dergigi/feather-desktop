pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Controls.impl as ControlsImpl

Dialog {
    id: picker
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(524, parent ? parent.width - 24 : 524)
    height: Math.min(528, parent ? parent.height - 24 : 528)
    modal: true
    focus: true
    padding: height < 300 ? 8 : 16
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
    Overlay.modal: Rectangle { color: "#85000000" }
    Material.foreground: ink
    Material.accent: blue
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property string query: field.text.trim()
    readonly property var categories: [
        {key: "smileys", icon: "emoji", name: qsTr("Smileys and emotion")},
        {key: "people", icon: "people", name: qsTr("People and body")},
        {key: "nature", icon: "leaf", name: qsTr("Animals and nature")},
        {key: "food", icon: "recipe", name: qsTr("Food and drink")},
        {key: "travel", icon: "plane", name: qsTr("Travel and places")},
        {key: "activities", icon: "ball", name: qsTr("Activities")},
        {key: "objects", icon: "bulb", name: qsTr("Objects")},
        {key: "symbols", icon: "heart", name: qsTr("Symbols")},
        {key: "flags", icon: "report-flag", name: qsTr("Flags")}
    ]
    property int category: 0
    property var customChoices: []
    property var recentChoices: []
    property var sentChoices: []
    property var selection: null
    signal chosen(var choice)

    // Snapshot the account's choices. Nothing here signs or changes reaction history.
    function show(custom, recent, sent, selectedChoice = null) {
        field.clear()
        category = 0
        customChoices = custom || []
        recentChoices = (recent || []).filter(choice => !choice.image)
        sentChoices = sent || []
        selection = selectedChoice
        open()
        load()
    }
    function load() {
        emojiIndex.search(query, customChoices, query ? "" : categories[category].key)
    }
    function selectCategory(index) {
        category = (index + categories.length) % categories.length
        load()
        grid.forceActiveFocus()
    }
    function pick(choice) {
        if (!choice?.content || !visible) return
        const result = {content: choice.content, image: choice.image || ""}
        close()
        chosen(result)
    }
    function same(a, b) {
        return a?.content === b.content && (a.image || "") === (b.image || "")
    }
    onQueryChanged: if (visible) load()
    onOpened: field.forceActiveFocus()
    onClosed: {
        emojiIndex.clear()
        customChoices = []
        recentChoices = []
        sentChoices = []
        selection = null
        field.clear()
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: picker.visible
        onActivated: { field.forceActiveFocus(); field.selectAll() }
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: picker.visible && !picker.query
        onActivated: picker.selectCategory(picker.category + 1)
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: picker.visible && !picker.query
        onActivated: picker.selectCategory(picker.category - 1)
    }

    component SymbolButton: ToolButton {
        id: symbol
        required property string glyph
        required property string description
        property bool selected: false
        icon.source: "qrc:/icons/" + glyph + ".svg"
        icon.width: 21
        icon.height: 21
        icon.color: selected || hovered || visualFocus ? picker.blue : picker.muted
        padding: 4
        Accessible.name: description
        Accessible.selected: selected
        ToolTip.text: description
        ToolTip.visible: hovered || visualFocus
        ToolTip.delay: 350
        background: Rectangle {
            anchors.centerIn: parent
            width: Math.min(symbol.height, symbol.width)
            height: width
            radius: width / 2
            color: picker.blue
            opacity: symbol.selected ? 0.18 : symbol.visualFocus || symbol.hovered ? 0.1 : 0
        }
    }
    component Choice: ToolButton {
        id: tile
        required property var modelData
        required property bool cursor
        readonly property bool sent: picker.sentChoices.some(entry => picker.same(entry, modelData))
        readonly property bool selected: picker.same(picker.selection, modelData)
        readonly property string label: modelData.image ? modelData.content : modelData.name || modelData.content
        focusPolicy: Qt.NoFocus
        padding: 0
        Accessible.name: sent ? qsTr("Remove %1 reaction").arg(label) : qsTr("React with %1").arg(label)
        Accessible.selected: selected
        ToolTip.text: modelData.image ? label + "\n" + modelData.image : label
        ToolTip.visible: hovered || cursor
        ToolTip.delay: 500
        ToolTip.timeout: 2400
        onClicked: picker.pick(modelData)
        contentItem: Item {
            Image {
                id: picture
                anchors.centerIn: parent
                width: 26
                height: 26
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                sourceSize: Qt.size(78, 78)
                source: tile.modelData.image ? backend.imageSource(tile.modelData.image) : ""
            }
            Text {
                anchors.centerIn: parent
                width: parent.width - 4
                visible: !tile.modelData.image || picture.status === Image.Error
                    || (picture.status === Image.Ready && picture.implicitWidth < 2)
                text: tile.modelData.content
                textFormat: Text.PlainText
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: tile.modelData.image ? 12 : 26
                elide: Text.ElideRight
                color: picker.ink
            }
            ControlsImpl.IconImage {
                visible: tile.sent
                source: "qrc:/icons/check.svg"
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                sourceSize: Qt.size(15, 15)
                color: picker.blue
            }
        }
        background: Rectangle {
            anchors.centerIn: parent
            width: Math.min(44, tile.width, tile.height)
            height: width
            radius: width / 2
            border.color: tile.cursor ? picker.blue : "transparent"
            color: Qt.alpha(picker.blue, tile.selected ? 0.23 : tile.hovered || tile.cursor ? 0.12 : 0)
        }
    }

    component Strip: ListView {
        id: row
        required property Item above
        required property Item below
        Layout.fillWidth: true
        Layout.preferredHeight: 48
        visible: !picker.query && count > 0
        clip: true
        activeFocusOnTab: true
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar { height: 3 }
        keyNavigationWraps: true
        Keys.onUpPressed: above.forceActiveFocus()
        Keys.onDownPressed: below.forceActiveFocus()
        Keys.onReturnPressed: picker.pick(model[currentIndex])
        Keys.onEnterPressed: picker.pick(model[currentIndex])
        WheelHandler {
            enabled: row.contentWidth > row.width
            onWheel: event => {
                const delta = event.pixelDelta.y || event.angleDelta.y / 2
                row.contentX = Math.max(row.originX, Math.min(row.originX + row.contentWidth - row.width,
                                                              row.contentX - delta))
            }
        }
        delegate: Choice {
            width: 48
            height: 48
            cursor: row.activeFocus && ListView.isCurrentItem
        }
    }

    contentItem: ColumnLayout {
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            TextField {
                id: field
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 48
                maximumLength: 100
                Accessible.name: qsTr("Search emojis")
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    x: field.leftPadding
                    width: Math.max(0, field.width - field.leftPadding - field.rightPadding)
                    visible: !field.text && !field.preeditText
                    text: field.Accessible.name
                    color: picker.muted
                    font: field.font
                    elide: Text.ElideRight
                }
                selectByMouse: true
                leftPadding: 42
                rightPadding: clearButton.visible ? 42 : 12
                background: Rectangle {
                    radius: 22
                    color: Qt.alpha(picker.blue, 0.08)
                    border.color: field.activeFocus ? picker.blue : "transparent"
                }
                ControlsImpl.IconImage {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 12
                    source: "qrc:/icons/search.svg"
                    sourceSize: Qt.size(20, 20)
                    color: picker.muted
                }
                SymbolButton {
                    id: clearButton
                    visible: !!field.text
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    width: 40
                    height: 40
                    glyph: "close"
                    description: qsTr("Clear search")
                    onClicked: { field.clear(); field.forceActiveFocus() }
                }
                Keys.onDownPressed: {
                    if (custom.visible) custom.forceActiveFocus()
                    else if (recent.visible) recent.forceActiveFocus()
                    else grid.forceActiveFocus()
                }
                onAccepted: if (picker.query && grid.count && !emojiIndex.busy) picker.pick(grid.model[0])
            }
            SymbolButton {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                glyph: "close"
                description: qsTr("Close")
                onClicked: picker.close()
            }
        }
        Strip {
            id: custom
            Accessible.name: qsTr("Custom emoji")
            above: field
            below: recent.visible ? recent : grid
            model: picker.query ? [] : picker.customChoices
        }
        Strip {
            id: recent
            Accessible.name: qsTr("Recent reactions")
            above: custom.visible ? custom : field
            below: grid
            model: picker.query ? [] : picker.recentChoices
        }
        RowLayout {
            visible: !picker.query
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: picker.categories
                SymbolButton {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 40
                    glyph: modelData.icon
                    description: modelData.name
                    selected: picker.category === index
                    onClicked: picker.selectCategory(index)
                }
            }
        }
        GridView {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            readonly property int columns: Math.max(1, Math.floor((width - 8) / 48))
            cellWidth: Math.max(1, (width - 8) / columns)
            cellHeight: 48
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            activeFocusOnTab: true
            Accessible.name: picker.query ? qsTr("Search results") : picker.categories[picker.category].name
            ScrollBar.vertical: ScrollBar {}
            model: emojiIndex.results
            onModelChanged: {
                currentIndex = 0
                positionViewAtBeginning()
            }
            Keys.onUpPressed: event => {
                if (currentIndex >= columns) {
                    event.accepted = false
                    return
                }
                if (recent.visible) recent.forceActiveFocus()
                else if (custom.visible) custom.forceActiveFocus()
                else field.forceActiveFocus()
            }
            Keys.onReturnPressed: if (!emojiIndex.busy) picker.pick(model[currentIndex])
            Keys.onEnterPressed: if (!emojiIndex.busy) picker.pick(model[currentIndex])
            delegate: Choice {
                width: grid.cellWidth
                height: grid.cellHeight
                cursor: grid.activeFocus && GridView.isCurrentItem
            }
            BusyIndicator {
                parent: grid
                anchors.centerIn: parent
                width: 32
                height: 32
                running: emojiIndex.busy
            }
            Label {
                parent: grid
                anchors.centerIn: parent
                width: grid.width - 16
                visible: !grid.count && !emojiIndex.busy
                color: picker.muted
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: emojiIndex.failed ? qsTr("Emoji search unavailable") : qsTr("No emojis found")
            }
        }
    }
}
