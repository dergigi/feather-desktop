pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: control
    required property string actionKey
    required property string glyph
    required property string label
    required property color tint
    property bool selected: false
    signal confirmed()

    implicitWidth: 48
    implicitHeight: 48
    activeFocusOnTab: true
    readonly property bool available: visible && enabled && Window.active && !!actionKey
    readonly property bool keyboardFocus: selected || activeFocus
    readonly property int duration: 800
    property int input: 0
    property real charge: 0
    property real started: 0
    readonly property bool animate: Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion

    // A delegate can be reassigned to another person while the key is held.
    onActionKeyChanged: if (input || charge > 0) {
        cancel()
        motion.stop()
        charge = 0
    }
    onAvailableChanged: if (!available) cancel()
    onKeyboardFocusChanged: if (!keyboardFocus && input > 0) cancel()

    function moveTo(value, milliseconds, ease) {
        motion.stop()
        motion.to = value
        motion.duration = animate ? milliseconds : 0
        motion.easing.type = ease
        motion.start()
    }
    function begin(source) {
        if (input || !available) return
        input = source
        started = Date.now()
        deadline.interval = duration
        deadline.restart()
        motion.stop()
        charge = 0
        moveTo(1, duration, Easing.InOutCubic)
    }
    function cancel() {
        if (input) release(input, false)
    }
    function release(source, coast = true) {
        if (!input || input !== source) return
        input = 0
        deadline.stop()
        if (coast && charge < 0.5) moveTo(0.5, 220, Easing.OutCubic)
        else moveTo(0, 420, Easing.InOutCubic)
    }
    function commit() {
        if (!available) return
        input = 0
        deadline.stop()
        motion.stop()
        charge = 1
        moveTo(0, 420, Easing.InOutCubic)
        confirmed()
    }
    // Never use the end of an animation to authorize the change.
    Timer {
        id: deadline
        onTriggered: {
            if (!control.input || !control.available) return
            const elapsed = Math.max(0, Date.now() - control.started)
            if (elapsed < control.duration) {
                interval = control.duration - elapsed
                restart()
            } else control.commit()
        }
    }
    NumberAnimation {
        id: motion
        target: control
        property: "charge"
        onFinished: if (to === 0.5) control.moveTo(0, 420, Easing.InOutCubic)
    }

    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.focusable: true
    Accessible.description: qsTr("Hold Space or use the toggle action to confirm.")
    // Qt exposes separate press and toggle actions to assistive technology.
    // Press demonstrates the gesture. Toggle is the explicit long-click action.
    Accessible.onPressAction: {
        if (!input) {
            begin(-2)
            release(-2)
        }
    }
    Accessible.onToggleAction: if (!input) commit()

    function handles(key) {
        return key === Qt.Key_Space || key === Qt.Key_Enter || key === Qt.Key_Return || key === Qt.Key_Delete
    }
    Keys.onPressed: event => {
        if (!handles(event.key)) return
        event.accepted = true
        if (!event.isAutoRepeat) begin(event.key)
    }
    Keys.onReleased: event => {
        if (!handles(event.key)) return
        event.accepted = true
        if (!event.isAutoRepeat) release(event.key)
    }
    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: control.begin(-1)
        onReleased: control.release(-1)
        onExited: control.release(-1, false)
        onCanceled: control.release(-1, false)
    }
    Rectangle {
        anchors.centerIn: parent
        width: 40
        height: 40
        radius: 20
        color: control.tint
        opacity: control.activeFocus ? 0.2 : pointer.containsMouse ? 0.1 : 0
    }
    ControlsImpl.IconImage {
        anchors.centerIn: parent
        source: "qrc:/icons/" + control.glyph + ".svg"
        sourceSize: Qt.size(20, 20)
        color: control.tint
        opacity: enabled ? 1 : 0.5
    }
    Canvas {
        anchors.centerIn: parent
        width: 40
        height: 40
        visible: control.charge > 0
        readonly property real progress: control.charge
        onProgressChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = control.tint
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.beginPath()
            ctx.arc(20, 20, 18, -Math.PI / 2, (2 * progress - 0.5) * Math.PI)
            ctx.stroke()
        }
    }
}
