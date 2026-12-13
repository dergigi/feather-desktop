import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: indicator
    required property ListView viewport
    required property Item row
    required property bool publishing
    required property bool foreground
    required property color tint
    property bool badge: false
    property string progress: ""
    readonly property string label: progress || (publishing ? qsTr("Publishing") : qsTr("Queued for delivery"))
    implicitWidth: 14
    implicitHeight: 14
    Accessible.role: Accessible.Graphic
    Accessible.name: label
    Accessible.ignored: badge
    ToolTip.visible: hover.hovered
    ToolTip.delay: 350
    ToolTip.text: label
    HoverHandler { id: hover; enabled: !indicator.badge }

    // ListView keeps a margin of laid-out delegates outside the clip. Check
    // the indicator itself, since a single long post may span several screens.
    readonly property bool animate: {
        if (!publishing || !foreground || !visible || !Window.active || !viewport?.visible || !row?.height)
            return false
        const motion = Application.styleHints.accessibility?.motionPreference
        if (motion !== undefined && motion === Qt.ReducedMotion) return false
        const top = row.y + mapToItem(row, 0, 0).y - viewport.contentY
        return top < viewport.height && top + height > 0
    }

    ControlsImpl.IconImage {
        id: glyph
        anchors.centerIn: parent
        color: indicator.tint
        opacity: indicator.badge ? 0.9 : 0.65
        sourceSize: Qt.size(14, 14)
        source: "qrc:/icons/hourglass.svg"
    }
    SequentialAnimation {
        running: indicator.animate
        loops: Animation.Infinite
        onRunningChanged: if (!running) glyph.rotation = 0
        PauseAnimation { duration: 1650 }
        NumberAnimation {
            target: glyph
            property: "rotation"
            from: 0
            to: 180
            duration: 350
            easing.type: Easing.InOutCubic
        }
    }
}
