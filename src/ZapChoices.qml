pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GridLayout {
    id: grid
    property var amounts: []
    readonly property var presets: amounts.length ? amounts : ["21", "42", "69", "210", "420", "2100", "9001"]
    readonly property int cells: Math.ceil((presets.length + 2) / 3) * 3
    property string sats: ""
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal picked(string value, bool compose)

    columns: 3
    columnSpacing: 4
    rowSpacing: 0
    Repeater {
        model: grid.cells
        ToolButton {
            id: choice
            required property int index
            readonly property string value: grid.presets[index] || ""
            readonly property bool custom: index === grid.cells - 2
            readonly property bool compose: index === grid.cells - 1
            readonly property bool selected: !!value && grid.sats === value
            readonly property string shortcut: "Alt+" + (custom ? "A" : compose ? "M" : String(index + 1))
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.minimumWidth: 0
            Layout.preferredHeight: 48
            enabled: !!value || custom || compose
            opacity: enabled ? 1 : 0
            padding: 4
            Accessible.name: custom ? qsTr("Custom zap amount") : compose ? qsTr("Add public message")
                : qsTr("%1 sats").arg(value)
            Accessible.ignored: !enabled
            Accessible.selected: selected
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: Accessible.name + "  " + shortcut
            ToolTip.delay: 350
            icon.source: custom ? "qrc:/icons/plus.svg" : compose ? "qrc:/icons/chat.svg" : ""
            icon.color: grid.blue
            background: Rectangle {
                radius: height / 2
                color: choice.selected ? (theme.light ? "#d9effc" : "#234258")
                    : choice.hovered ? (theme.light ? "#eef6fa" : "#1d2c37") : "transparent"
                border.color: grid.blue
                border.width: choice.visualFocus ? 2 : 0
            }
            Text {
                anchors.fill: parent
                anchors.margins: 4
                text: choice.value.replace(/\B(?=(\d{3})+(?!\d))/g, Qt.locale().groupSeparator)
                color: grid.blue
                font.weight: choice.selected ? Font.Bold : Font.Normal
                font.pixelSize: 15
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 8
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: grid.picked(value, compose)
            Shortcut {
                enabled: grid.visible && choice.enabled
                autoRepeat: false
                sequence: choice.shortcut
                onActivated: choice.click()
            }
        }
    }
}
