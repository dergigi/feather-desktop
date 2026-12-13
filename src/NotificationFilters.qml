pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: bar
    required property int mask
    required property real accountSpace
    required property Item searchHost
    readonly property real searchHeight: field.height + 8
    property alias query: field.text
    readonly property bool editing: field.activeFocus
    signal change(int mask)
    signal search(string query)
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property var filters: [
        [0, "bell", mask ? qsTr("Clear notification filters") : qsTr("All notifications")],
        [1, "chat", qsTr("Replies")], [2, "heart", qsTr("Reactions")],
        [4, "bolt", qsTr("Zaps and nutzaps")], [8, "repost", qsTr("Reposts")],
        [16, "", qsTr("Mentions")]
    ]
    implicitHeight: 64
    implicitWidth: 360

    function toggle(bit) { change(bit ? mask ^ bit : 0) }
    function focusSearch() {
        field.forceActiveFocus()
        field.selectAll()
    }
    function finishSearch() {
        if (debounce.running) apply()
        field.focus = false
    }
    function apply() {
        debounce.stop()
        search(field.text.trim())
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: -bar.accountSpace / 2
        y: 8
        spacing: Math.max(0, Math.min(20, (bar.width - bar.accountSpace - 304) / 5))
        Repeater {
            model: bar.filters
            ToolButton {
                id: category
                required property var modelData
                readonly property int bit: modelData[0]
                readonly property bool selected: bit ? !!(bar.mask & bit) : !bar.mask
                width: 48
                height: 48
                enabled: !!bit || !!bar.mask
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData[2]
                Accessible.checkable: !!bit
                Accessible.checked: selected
                ToolTip.visible: hovered
                ToolTip.text: modelData[2]
                ToolTip.delay: 350
                icon.source: modelData[1] ? "qrc:/icons/" + modelData[1] + ".svg" : ""
                icon.color: selected ? bar.blue : bar.muted
                icon.width: 24
                icon.height: 24
                text: bit === 16 ? "@" : ""
                font.pixelSize: 22
                Material.foreground: selected ? bar.blue : bar.muted
                background: Rectangle {
                    radius: width / 2
                    color: category.selected ? (theme.light ? "#d9effc" : "#234258")
                        : category.hovered || !category.bit ? (theme.light ? "#eef6fa" : "#1d2c37") : "transparent"
                    border.width: category.bit ? 0 : 1
                    border.color: theme.light ? "#c9d7df" : "#3e505e"
                }
                onClicked: bar.toggle(bit)
            }
        }
    }

    Timer { id: debounce; interval: 200; onTriggered: bar.apply() }
    TextField {
        id: field
        // Keep the query alive when switching pages, but scroll the field with the rows.
        parent: bar.searchHost
        visible: bar.visible
        onVisibleChanged: if (!visible && focus) bar.finishSearch()
        x: 24
        y: 4
        width: bar.width - 48
        height: 40
        leftPadding: 36
        rightPadding: 44
        font.pixelSize: 13
        maximumLength: 256
        selectByMouse: true
        Accessible.name: qsTr("Search notifications")
        Label {
            x: field.leftPadding
            anchors.verticalCenter: parent.verticalCenter
            visible: !field.text && !field.inputMethodComposing
            color: bar.muted
            font.pixelSize: 13
            text: qsTr("Search notifications")
        }
        background: Rectangle {
            radius: 16
            color: theme.light ? "#f5fafd" : "#18232b"
            border.width: bar.editing ? 1 : 0
            border.color: bar.blue
        }
        ControlsImpl.IconImage {
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            source: "qrc:/icons/search.svg"
            sourceSize: Qt.size(16, 16)
            color: bar.muted
        }
        ToolButton {
            visible: !!field.text
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 40
            icon.width: 16
            icon.height: 16
            icon.source: "qrc:/icons/close.svg"
            icon.color: bar.muted
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Clear search")
            onClicked: { field.clear(); bar.apply() }
        }
        onTextEdited: debounce.restart()
        onAccepted: bar.finishSearch()
        Keys.onEscapePressed: bar.finishSearch()
    }
}
