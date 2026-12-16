pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T

// Adapted from Feather's CacheBudgetSlider.kt (MIT, Gigi).
// Keys and accessibility step through choices. Pointer positions, ticks
// and usage all share a linear byte scale, including the space below 128 MB.
T.Slider {
    id: control
    required property color accent
    required property color muted
    readonly property var limits: [128, 256, 512, 1024, 2048, 5120, 10240]
    readonly property int maximum: limits[limits.length - 1]
    readonly property int limit: limits[drag.pressed ? drag.selection : Math.round(value)]
    readonly property real used: (mediaStorage?.usedBytes ?? 0) / 1048576
    readonly property string limitText: limit >= 1024 ? (limit / 1024) + " GB" : limit + " MB"
    readonly property string usedText: used >= 1024 ? (used / 1024).toLocaleString(Qt.locale(), "f", 1) + " GB"
        : used > 0 && used < 1 ? "<1 MB" : Math.floor(used) + " MB"
    readonly property color usageColor: {
        const fraction = used / limit
        const green = theme.light ? "#2e7d32" : "#81c784"
        const orange = theme.light ? "#ef6c00" : "#ffb74d"
        const red = theme.light ? "#c62828" : "#ef9a9a"
        if (fraction <= 0.5) return green
        if (fraction < 0.75) return Qt.tint(green, Qt.alpha(orange, (fraction - 0.5) / 0.25))
        return Qt.tint(orange, Qt.alpha(red, Math.min(1, (fraction - 0.75) / 0.2)))
    }
    implicitHeight: 40
    implicitWidth: 200
    Accessible.name: qsTr("Media cache limit")
    Accessible.description: limitText + " · " + qsTr("%1 cached").arg(usedText)
    from: 0
    to: limits.length - 1
    stepSize: 1
    snapMode: T.Slider.SnapAlways
    value: mediaStorage ? limits.indexOf(mediaStorage.budgetMiB) : 0
    onMoved: mediaStorage.budgetMiB = limits[Math.round(value)]

    background: Item {
        x: 4
        width: control.width - 8
        height: control.height
        transform: Scale { origin.x: control.width / 2 - 4; xScale: control.mirrored ? -1 : 1 }
        component Segment: Rectangle {
            required property real amount
            visible: amount > 0
            x: -4
            height: 8
            radius: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 8 + parent.width * Math.min(1, amount / control.maximum)
        }
        Segment { amount: control.maximum; color: Qt.alpha(control.muted, 0.22) }
        Segment { amount: control.limit; color: Qt.alpha(control.accent, 0.35) }
        Segment { amount: control.used; color: control.usageColor }
        Repeater {
            model: control.limits
            delegate: Rectangle {
                required property int modelData
                x: parent.width * modelData / control.maximum - 1
                anchors.verticalCenter: parent.verticalCenter
                width: 2; height: 2; radius: 1
                color: Qt.alpha(control.muted, 0.5)
            }
        }
    }
    handle: Rectangle {
        readonly property real fraction: control.limit / control.maximum
        x: 4 + (control.width - 8) * (control.mirrored ? 1 - fraction : fraction) - width / 2
        y: (control.height - height) / 2
        width: control.visualFocus || drag.pressed ? 6 : 4
        height: 36
        radius: 2
        color: control.accent
    }
    MouseArea {
        id: drag
        anchors.fill: parent
        z: 2
        property int selection: 0
        function selectAt(x) {
            const fraction = (x - 4) / Math.max(1, width - 8)
            const requested = (control.mirrored ? 1 - fraction : fraction) * control.maximum
            let i = 0
            while (i < control.to && requested > (control.limits[i] + control.limits[i + 1]) / 2) ++i
            selection = i
        }
        onPressed: mouse => {
            control.forceActiveFocus(Qt.MouseFocusReason)
            selectAt(mouse.x)
        }
        onPositionChanged: mouse => { if (pressed) selectAt(mouse.x) }
        onReleased: mediaStorage.budgetMiB = control.limits[selection]
    }
}
