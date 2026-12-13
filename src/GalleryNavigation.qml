pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Rectangle {
    id: bar
    required property int count
    required property int index
    required property color ink
    required property color backdrop
    signal step(int direction)
    signal interacted()
    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: 8
    visible: count > 1
    width: navigation.width
    height: 48
    radius: 24
    color: Qt.alpha(backdrop, 0.55)

    component Arrow: ToolButton {
        id: arrow
        required property int direction
        implicitWidth: 48
        implicitHeight: 48
        enabled: direction < 0 ? bar.index > 0 : bar.index + 1 < bar.count
        opacity: enabled ? 1 : 0.3
        icon.source: direction < 0 ? "icons/previous.svg" : "icons/next.svg"
        icon.color: bar.ink
        icon.width: 22
        icon.height: 22
        Accessible.name: direction < 0 ? qsTr("Previous image") : qsTr("Next image")
        ToolTip.visible: hovered
        ToolTip.text: Accessible.name
        ToolTip.delay: 350
        onHoveredChanged: if (hovered) bar.interacted()
        onPressedChanged: if (pressed) bar.interacted()
        onClicked: bar.step(direction)
        background: Rectangle {
            radius: width / 2
            color: arrow.hovered ? Qt.alpha(bar.ink, 0.13) : "transparent"
            border.width: arrow.visualFocus ? 2 : 0
            border.color: theme.light ? "#2479a9" : "#79c4f2"
        }
    }
    Row {
        id: navigation
        spacing: 16
        Arrow { direction: -1 }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: (bar.index + 1) + " / " + bar.count
            color: bar.ink
        }
        Arrow { direction: 1 }
    }
}
