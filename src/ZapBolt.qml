// Adapted from Feather's NoteZap.kt (MIT, Gigi).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: bolt
    required property Account session
    required property var note
    required property color tint
    required property bool foreground
    property ListView viewport
    property Item row
    width: 24
    height: 24

    readonly property string noteId: note.id || ""
    readonly property bool pending: !!noteId && session.pending("zap", noteId)
    readonly property bool confirmed: !!note.zapped || !!session.history.paid?.includes(noteId)
    readonly property bool quick: !pending && session.canQuickZap(note)
    readonly property string label: pending ? qsTr("Zap in progress")
        : quick ? qsTr("Quick zap · 21 sats") + " (Z) · " + qsTr("Right-click to choose an amount") + " (Shift+Z)"
        : confirmed ? qsTr("Zapped") : qsTr("Zap")
    readonly property bool reduced: Application.styleHints.accessibility?.motionPreference === Qt.ReducedMotion
    function onScreen() {
        if (!foreground || !visible || !Window.active || reduced) return false
        if (!viewport) return true
        // A cached delegate or the footer of a long note can be outside the clip.
        if (!row?.height || !viewport.visible) return false
        const top = row.y + mapToItem(row, 0, 0).y - viewport.contentY
        return top < viewport.height && top + height > 0
    }

    // Only a new payment result for this visible note can start a pulse.
    // Finding a receipt or restoring history only changes the resting tint.
    Connections {
        target: bolt.session
        function onZapConfirmed(id) {
            if (id === bolt.noteId && bolt.onScreen()) pulse.restart()
        }
        function onPubkeyChanged() { pulse.stop() }
    }
    onNoteIdChanged: pulse.stop()
    readonly property bool pulsing: pulse.running && !pending && onScreen()
    onPulsingChanged: if (!pulsing) pulse.stop()
    property real phase: 0
    readonly property real glow: pulsing ? Math.sin(Math.PI * phase) : 0
    NumberAnimation {
        id: pulse
        target: bolt
        property: "phase"
        from: 0
        to: 1
        duration: 600
    }
    property real sheen: -1
    SequentialAnimation {
        running: bolt.pending && bolt.onScreen()
        onRunningChanged: if (!running) bolt.sheen = -1
        PauseAnimation { duration: 150 }
        NumberAnimation {
            target: bolt
            property: "sheen"
            from: 0
            to: 1
            duration: 1100
            loops: Animation.Infinite
        }
    }

    readonly property color base: pulsing ? Qt.tint("#ffb300", Qt.rgba(1, 244/255, 191/255, glow))
        : confirmed ? "#ffb300" : quick ? session.blue : tint
    // Use the ordinary clipped icon for idle rows. Only the animated
    // gradient needs a shape, which can paint past a software viewport.
    ControlsImpl.IconImage {
        anchors.centerIn: parent
        visible: !effect.active
        sourceSize: Qt.size(20, 20)
        source: "qrc:/icons/bolt.svg"
        color: bolt.base
    }
    Loader {
        id: effect
        anchors.fill: parent
        active: bolt.pulsing || bolt.sheen >= 0
        sourceComponent: Shape {
            preferredRendererType: Shape.CurveRenderer
            scale: (20 / 24) * (1 + 0.18 * bolt.glow)
            ShapePath {
                strokeColor: "transparent"
                fillGradient: LinearGradient {
                    x1: 24 * (-1 + 3 * bolt.sheen)
                    y1: 24
                    x2: x1 + 24 * 0.65
                    y2: 0
                    GradientStop { position: 0; color: bolt.base }
                    GradientStop { position: 0.5; color: Qt.tint(bolt.base, "#e6ffffff") }
                    GradientStop { position: 1; color: bolt.base }
                }
                // Material Icons bolt, Google, Apache-2.0. Same path as Android's zap.xml.
                PathSvg { path: "M11,21h-1l1,-7H7.5c-0.58,0 -0.57,-0.32 -0.38,-0.66C7.31,13 7.17,13.26 7.19,13.22 8.48,10.94 10.42,7.54 13,3h1l-1,7h3.5c0.49,0 0.56,0.33 0.47,0.51l-0.07,0.15C12.96,17.55 11,21 11,21z" }
            }
        }
    }
    ControlsImpl.IconImage {
        visible: bolt.reduced && bolt.pending
        x: 21; y: 17
        sourceSize: Qt.size(12, 12)
        source: "qrc:/icons/hourglass.svg"
        color: bolt.tint
    }
}
