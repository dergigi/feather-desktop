// Adapted from Feather's FirstUseHint (MIT, Gigi).
import QtQuick
import QtQuick.Controls

AbstractButton {
    id: hint
    required property color surface
    required property color ink
    property bool centered: false
    property bool pointsUp: false
    width: Math.min(360, parent.width - 48, caption.implicitWidth + 36)
    height: caption.implicitHeight + 44
    leftPadding: 18
    rightPadding: 18
    topPadding: pointsUp ? 28 : 16
    bottomPadding: pointsUp ? 16 : 28
    Accessible.description: qsTr("Dismiss hint")
    contentItem: Label {
        id: caption
        color: hint.ink
        text: hint.text
        font.pixelSize: 14
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
    background: Item {
        Rectangle {
            width: 17
            height: width
            rotation: 45
            color: hint.surface
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: hint.pointsUp && !hint.centered ? (parent.width / 2 - 24) * (hint.mirrored ? -1 : 1) : 0
            y: (hint.pointsUp ? 12 : parent.height - 12) - height / 2
        }
        Rectangle {
            width: parent.width
            height: parent.height - 12
            y: hint.pointsUp ? 12 : 0
            color: hint.surface
            radius: 20
            border.width: hint.visualFocus ? 1 : 0
            border.color: hint.ink
        }
    }
}
