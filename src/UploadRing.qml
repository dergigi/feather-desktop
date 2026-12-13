import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Item {
    id: ring
    required property color tint
    // Preparation and server-side copying have no byte count.
    required property int percent
    implicitWidth: 36
    implicitHeight: 36
    BusyIndicator {
        anchors.fill: parent
        Material.accent: ring.tint
        running: ring.visible && ring.percent < 0
    }
    Canvas {
        anchors.fill: parent
        visible: ring.percent >= 0
        readonly property real fraction: ring.percent / 100
        readonly property color tint: ring.tint
        onFractionChanged: requestPaint()
        onTintChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.strokeStyle = tint
            ctx.globalAlpha = 0.18
            ctx.beginPath()
            ctx.arc(18, 18, 16, 0, 2 * Math.PI)
            ctx.stroke()
            ctx.globalAlpha = 1
            ctx.beginPath()
            ctx.arc(18, 18, 16, -Math.PI / 2, (2 * fraction - 0.5) * Math.PI)
            ctx.stroke()
        }
    }
    Label {
        anchors.centerIn: parent
        visible: ring.percent >= 0
        text: ring.percent + "%"
        font.pixelSize: 11
        color: ring.tint
    }
}
