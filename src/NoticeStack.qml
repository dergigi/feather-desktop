pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Column {
    id: stack
    required property Item compose
    required property Item column
    required property bool animate
    required property real bottomInset
    required property bool reading
    required property bool foreground
    required property color surface
    required property color blue
    required property color ink
    signal undo(var edit)
    signal recover(var draft)

    parent: Overlay.overlay
    spacing: 8
    // Keep an expanded message in the active feed, even as the deck
    // slides or changes the number of visible columns.
    readonly property real columnLeft: column ? Math.max(0, Math.min(parent.width - column.width,
        scenePosition(column).x - scenePosition(parent).x)) : 0
    x: columnLeft + (column ? 16 : 24)
    // mapToItem alone doesn't track movement of the button's ancestors.
    function scenePosition(item) {
        let x = 0, y = 0
        while (item) {
            x += item.x
            y += item.y
            item = item.parent
        }
        return Qt.point(x, y)
    }
    readonly property point anchor: {
        if (column) {
            if (!compose.visible) return Qt.point(columnLeft + column.width - 4, parent.height - 16)
            return Qt.point(columnLeft + compose.x, compose.y + compose.height)
        }
        if (!reading || !compose.visible) return Qt.point(parent.width - 92, parent.height - 80)
        const button = scenePosition(compose), origin = scenePosition(parent)
        return Qt.point(button.x - origin.x, button.y + compose.height - origin.y)
    }
    width: Math.max(56, Math.min(column || reading ? parent.width : 480, anchor.x - x - 12))
    readonly property real stackBottom: Math.min(anchor.y, parent.height - bottomInset - 12)
    readonly property real maxMessageHeight: Math.max(56, stackBottom - 16 - (messages.count - 1) * (56 + spacing))
    y: Math.max(16, stackBottom - height)
    property int serial: 0
    property int expanded: -1
    readonly property bool empty: messages.count === 0
    ListModel { id: messages }
    function clear() { messages.clear(); expanded = -1 }
    function push(message, warning, details, edit, draft) {
        if (!message?.trim()) return
        warning = !!warning
        details = details || ""
        if (!edit && !draft) {
            for (let i = 0; i < messages.count; ++i) {
                const m = messages.get(i)
                if (!m.action && m.body === message && m.warning === warning && m.details === details) {
                    messages.remove(i)
                    break
                }
            }
        }
        if (messages.count === 3) messages.remove(0)
        expanded = ++serial
        messages.append({uid: serial, body: message, warning, details,
            action: edit ? "undo" : draft ? "draft" : "", target: edit?.target || draft?.target || "",
            payload: edit || draft ? JSON.stringify(edit || draft) : ""})
        return serial
    }
    function invalidate(action, target) {
        for (let i = messages.count - 1; i >= 0; --i) {
            const m = messages.get(i)
            if (m.action === action && m.target === target) messages.remove(i)
        }
    }
    function latest(action) {
        for (let i = messages.count - 1; i >= 0; --i) {
            const m = messages.get(i)
            if (m.action === action) {
                perform(action, m.payload)
                return
            }
        }
    }
    function perform(action, payload) {
        if (action === "undo") undo(JSON.parse(payload))
        if (action === "draft" && reading) recover(JSON.parse(payload))
    }
    function dismiss(uid) {
        for (let i = 0; i < messages.count; ++i)
            if (messages.get(i).uid === uid) { messages.remove(i); return }
    }
    function cycle() {
        for (let i = messages.count - 1; i >= 0; --i) {
            if (messages.get(i).uid === expanded) {
                expanded = i ? messages.get(i - 1).uid : -1
                return
            }
        }
        if (messages.count) expanded = messages.get(messages.count - 1).uid
    }
    function current() {
        for (let i = 0; i < items.count; ++i) {
            if (messages.get(i).uid === expanded) return items.itemAt(i)
        }
        return null
    }
    CommandKey {
        sequence: "Alt+N"
        enabled: !stack.empty
        onActivated: stack.cycle()
    }
    CommandKey {
        sequence: "Alt+Shift+N"
        enabled: !stack.empty
        onActivated: {
            const item = stack.current()
            if (item) item.held = !item.held
        }
    }
    CommandKey {
        sequence: "Alt+C"
        enabled: !stack.empty
        onActivated: stack.current()?.copyDetails()
    }
    Repeater {
        id: items
        model: messages
        delegate: Item {
            id: slot
            required property int uid
            required property string body
            required property string action
            required property string payload
            required property string details
            required property bool warning
            readonly property bool expanded: stack.expanded === uid
            readonly property bool canCopy: !!details.trim() && details !== body
            function copyDetails() {
                if (!canCopy) return
                backend.copySelection(details)
                if (!action) stack.dismiss(uid)
            }
            property bool held: false
            readonly property bool stopped: held || !stack.foreground || toggle.pressed || tap.pressed
                || scroll.moving || copyButton.pressed || actionButton.pressed
            property real expansion: expanded ? 1 : 0
            Behavior on expansion {
                enabled: stack.animate
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }
            width: 56 + (stack.width - 56) * expansion
            height: 56 + Math.max(0, scroll.height + 32 - 56) * expansion
            property real remaining
            NumberAnimation on remaining {
                from: 1; to: 0
                duration: theme.noticeDuration()
                paused: slot.stopped
                onFinished: stack.dismiss(slot.uid)
            }
            Popup {
                parent: stack.parent
                x: stack.x
                y: stack.y + slot.y
                z: 10000
                visible: true
                focus: false
                modal: false
                closePolicy: Popup.NoAutoClose
                enter: Transition {}
                exit: Transition {}
                clip: true
                width: slot.width
                height: slot.height
                padding: 0
                background: Rectangle { radius: 28; color: stack.surface }
                contentItem: Item {
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: slot.warning ? qsTr("Warning. %1").arg(slot.body) : slot.body
                    Component.onCompleted: Accessible.announce(Accessible.name)
                    ToolButton {
                        id: toggle
                        width: 56; height: 56
                        anchors.verticalCenter: parent.verticalCenter
                        focusPolicy: Qt.NoFocus
                        icon.source: slot.warning ? "qrc:/icons/warning.svg" : "qrc:/icons/info.svg"
                        icon.color: stack.blue
                        Accessible.name: slot.expanded ? qsTr("Collapse message")
                            : slot.warning ? qsTr("Show warning") : qsTr("Show information")
                        Accessible.description: slot.body + " " + (slot.stopped
                            ? qsTr("Countdown paused") : qsTr("Countdown running"))
                        RightClick {
                            targetId: String(slot.uid)
                            onTriggered: stack.dismiss(slot.uid)
                        }
                        onClicked: stack.expanded = slot.expanded ? -1 : slot.uid
                        background: Canvas {
                            property real fraction: slot.remaining
                            property color tint: stack.blue
                            property bool dim: slot.stopped
                            onFractionChanged: requestPaint()
                            onTintChanged: requestPaint()
                            onDimChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.reset()
                                ctx.strokeStyle = tint
                                ctx.lineWidth = 2
                                ctx.lineCap = "round"
                                for (const track of [true, false]) {
                                    ctx.globalAlpha = track ? 0.12 : dim ? 0.35 : 0.8
                                    ctx.beginPath()
                                    ctx.arc(28, 28, 24, -Math.PI / 2, Math.PI * ((track ? 1 : fraction) * 2 - 0.5))
                                    ctx.stroke()
                                }
                            }
                        }
                    }
                    Flickable {
                        id: scroll
                        visible: slot.expansion > 0
                        opacity: slot.expansion
                        enabled: slot.expanded
                        clip: true
                        x: 68
                        width: Math.max(1, stack.width - 80 - controls.width)
                        anchors.verticalCenter: parent.verticalCenter
                        height: Math.min(contentHeight, 168, stack.maxMessageHeight - 32)
                        contentHeight: label.implicitHeight
                        ScrollBar.vertical: ScrollBar {}
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        Label {
                            id: label
                            width: scroll.width
                            text: slot.body
                            color: stack.ink
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: slot.held ? qsTr("Resume countdown") : qsTr("Pause countdown")
                        Accessible.onPressAction: slot.held = !slot.held
                        TapHandler { id: tap; onTapped: slot.held = !slot.held }
                    }
                    Row {
                        id: controls
                        visible: slot.expansion > 0
                        opacity: slot.expansion
                        enabled: slot.expanded
                        x: stack.width - width - 4
                        anchors.verticalCenter: parent.verticalCenter
                        ToolButton {
                            id: copyButton
                            visible: slot.canCopy
                            width: 44; height: 44
                            focusPolicy: Qt.NoFocus
                            icon.source: "qrc:/icons/copy.svg"
                            icon.color: stack.blue
                            Accessible.name: qsTr("Copy details")
                            onClicked: slot.copyDetails()
                        }
                        ToolButton {
                            id: actionButton
                            visible: !!slot.action
                            enabled: slot.action !== "draft" || stack.reading
                            width: 44; height: 44
                            focusPolicy: Qt.NoFocus
                            icon.source: slot.action === "undo" ? "qrc:/icons/undo.svg" : "qrc:/icons/issue-draft.svg"
                            icon.color: stack.blue
                            Accessible.name: slot.action === "undo" ? qsTr("Undo") : qsTr("Reopen draft")
                            onClicked: stack.perform(slot.action, slot.payload)
                        }
                    }
                }
            }
        }
    }
}
