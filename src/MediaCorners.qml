pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.impl as ControlsImpl

// Only paint the four corners. This also works for moving video and very tall
// photos without rendering the whole surface into a second texture.
Item {
    id: frame
    property color surround: theme.light ? "#ffffff" : "#10171c"
    property color lowerSurround: surround
    anchors.fill: parent
    readonly property real side: Math.max(0, Math.min(12, width / 2, height / 2))
    Repeater {
        model: frame.visible && frame.side > 0 ? 4 : 0
        delegate: ControlsImpl.IconImage {
            required property int index
            width: frame.side
            height: width
            x: index === 1 || index === 2 ? frame.width - width : 0
            y: index >= 2 ? frame.height - height : 0
            rotation: index * 90
            color: index >= 2 ? frame.lowerSurround : frame.surround
            source: "qrc:/icons/media-corner.svg"
            sourceSize: Qt.size(12, 12)
        }
    }
}
