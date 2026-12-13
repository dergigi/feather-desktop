pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

RowLayout {
    id: estimate
    required property int minutes
    required property color tint
    readonly property int hours: Math.floor(minutes / 60)
    readonly property string description: minutes === 1 ? qsTr("Estimated reading time of one minute")
        : qsTr("Estimated reading time of %1 minutes").arg(minutes)
    visible: minutes > 0
    spacing: 4
    Accessible.role: Accessible.StaticText
    Accessible.name: description
    ToolTip.visible: hover.hovered
    ToolTip.delay: 450
    ToolTip.text: description
    HoverHandler { id: hover }
    ControlsImpl.IconImage {
        source: "qrc:/icons/reading-time.svg"
        sourceSize: Qt.size(14, 14)
        color: estimate.tint
        Accessible.ignored: true
    }
    Text {
        text: !estimate.hours ? qsTr("%1m").arg(estimate.minutes)
            : estimate.minutes % 60 === 0 ? qsTr("%1h").arg(estimate.hours)
            : qsTr("%1h %2m").arg(estimate.hours).arg(estimate.minutes % 60)
        color: estimate.tint
        font.pixelSize: 12
        font.weight: Font.Medium
        Accessible.ignored: true
    }
}
