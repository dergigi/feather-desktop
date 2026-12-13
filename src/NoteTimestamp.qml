pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Text {
    id: stamp
    required property ListView viewport
    required property Item delegateItem
    required property bool foreground
    required property real seconds
    required property string eventId
    // Notification timestamps are part of the row's click and hold target.
    property bool notification: false
    readonly property int mode: notification ? 2 : blockTime.mode
    readonly property bool inView: {
        if (!visible || !foreground || !Window.active || !viewport?.visible || !delegateItem?.height || !(seconds > 0))
            return false
        // A visible post may be taller than the viewport. Only its timestamp counts.
        const top = delegateItem.y + mapToItem(delegateItem, 0, 0).y - viewport.contentY
        return top < viewport.height && top + height > 0
    }
    readonly property real requested: mode === 1 && inView ? seconds : 0
    property int block: -1
    property real now: Date.now()
    readonly property int age: Math.max(0, Math.floor(now / 1000) - seconds)
    readonly property int unit: age >= 604800 ? 604800 : age >= 86400 ? 86400
        : age >= 3600 ? 3600 : age >= 60 ? 60 : 1
    readonly property int count: Math.floor(age / unit)
    readonly property string relative: (unit === 604800 ? qsTr("%1w") : unit === 86400 ? qsTr("%1d")
        : unit === 3600 ? qsTr("%1h") : unit === 60 ? qsTr("%1m") : qsTr("%1s")).arg(count)
    readonly property string absolute: {
        const date = new Date(seconds * 1000)
        const cutoff = new Date(now)
        cutoff.setFullYear(cutoff.getFullYear() - 1)
        return date.toLocaleString(Qt.locale(), date < cutoff ? qsTr("yyyy · MMM d · HH:mm") : qsTr("MMM d · HH:mm"))
    }
    readonly property string hint: mode === 2 ? qsTr("Show date and time")
        : mode === 0 ? qsTr("Show Bitcoin block height") : qsTr("Show time since publication")
    function schedule() {
        tick.stop()
        if (!inView || mode !== 2) return
        now = Date.now()
        tick.interval = Math.max(100, (unit - age % unit) * 1000 - now % 1000)
        tick.start()
    }
    function observe() {
        blockTime.watch(stamp, requested)
        block = requested ? blockTime.height(requested) : -1
    }
    Timer { id: tick; onTriggered: stamp.schedule() }
    onInViewChanged: schedule()
    onModeChanged: schedule()
    onSecondsChanged: schedule()
    onRequestedChanged: observe()
    Component.onCompleted: { schedule(); observe() }
    Connections {
        target: blockTime
        enabled: stamp.requested > 0
        function onHeightsChanged() { stamp.block = blockTime.height(stamp.requested) }
    }

    text: seconds <= 0 ? "" : mode === 2 ? relative
        : mode === 1 && block >= 0 ? block.toLocaleString(Qt.locale("en_US"), "f", 0) : absolute
    textFormat: Text.PlainText
    color: mode === 1 && block >= 0 || hit.containsMouse
        ? (theme.light ? "#2479a9" : "#79c4f2") : (theme.light ? "#647582" : "#a8bac6")
    horizontalAlignment: Text.AlignRight
    Accessible.ignored: notification
    Accessible.role: Accessible.Button
    Accessible.name: mode === 1 && block >= 0 ? qsTr("Bitcoin block %1 at note time").arg(text) : text
    Accessible.description: hint
    Accessible.onPressAction: if (!notification) blockTime.cycle()
    ToolTip.visible: hit.containsMouse
    ToolTip.delay: 500
    ToolTip.text: hint + "  ⇧T"
    MouseArea {
        id: hit
        enabled: !stamp.notification
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(36, stamp.paintedWidth)
        height: Math.max(30, stamp.height)
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) backend.copy(stamp.eventId, false)
            else blockTime.cycle()
        }
        onPressAndHold: backend.copy(stamp.eventId, false)
    }
}
