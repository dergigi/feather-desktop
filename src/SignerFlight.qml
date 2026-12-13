// Adapted from Feather's Onboarding.kt (MIT, Gigi).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Rectangle {
    id: flight
    required property color ink
    required property bool animate
    required property bool pending
    required property bool connected
    signal cancel()
    signal finished()
    property real phase: 0
    property real fall: 0
    property bool slow: false

    function settle() {
        if (pending || exitFlight.running) return
        if (connected && animate) exitFlight.start()
        else finished()
    }
    Component.onCompleted: settle()
    onPendingChanged: if (!pending) Qt.callLater(settle)
    Shortcut { sequence: "Escape"; enabled: flight.pending; autoRepeat: false; onActivated: flight.cancel() }

    // Keep the same position and angle when the signer answers mid-sway.
    NumberAnimation on phase {
        running: flight.animate && flight.pending
        from: 0; to: 2 * Math.PI
        duration: 5200
        loops: Animation.Infinite
    }
    ParallelAnimation {
        id: exitFlight
        NumberAnimation { target: flight; property: "fall"; to: 1; duration: 720; easing.type: Easing.InQuad }
        SequentialAnimation {
            PauseAnimation { duration: 360 }
            NumberAnimation { target: flight; property: "opacity"; to: 0; duration: 360; easing.type: Easing.InOutCubic }
        }
        onFinished: flight.finished()
    }
    Plume {
        width: Math.min(288, flight.width * 0.62, flight.height * 0.52)
        readonly property real sway: Math.sin(flight.phase)
        readonly property real drift: Math.sin(flight.fall * Math.PI * 1.5)
        x: (flight.width - width) / 2 + sway * 16 + drift * Math.min(84, flight.width * 0.1)
        y: (flight.height - height) / 2 + Math.sin(flight.phase * 2) * 7
           + flight.fall * (flight.height + height) / 2
        rotation: sway * 7 + drift * 18
    }
    Timer { running: flight.pending; interval: 2000; onTriggered: flight.slow = true }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(32, parent.height * 0.09)
        color: flight.ink
        text: qsTr("Connecting to your signer…")
        opacity: flight.slow && flight.pending ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: flight.animate ? 240 : 0 } }
    }
    ToolButton {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        visible: flight.slow && flight.pending
        icon.source: "icons/close.svg"
        icon.color: flight.ink
        Accessible.name: qsTr("Cancel")
        ToolTip.text: Accessible.name + " (Esc)"
        ToolTip.visible: hovered
        onClicked: flight.cancel()
    }
}
