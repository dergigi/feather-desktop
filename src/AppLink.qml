pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

ToolButton {
    id: link
    required property string destination
    required property string glyph
    required property string label
    required property string keys
    required property bool current
    visible: destination.startsWith("https://")
    implicitWidth: 44
    implicitHeight: 44
    focusPolicy: current ? Qt.TabFocus : Qt.NoFocus
    Accessible.name: label
    Accessible.description: destination
    icon.source: "qrc:/icons/" + glyph + ".svg"
    icon.color: theme.light ? "#2479a9" : "#79c4f2"
    icon.width: 22
    icon.height: 22
    ToolTip.visible: hovered || visualFocus
    ToolTip.text: label + "  (" + keys + ")\n" + destination
    ToolTip.delay: 400
    onClicked: Qt.openUrlExternally(destination)
    CommandKey {
        sequence: link.keys
        enabled: link.current && link.visible
        autoRepeat: false
        onActivated: link.click()
    }
}
