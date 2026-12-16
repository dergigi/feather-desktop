// Adapted from Feather's ZapSplits.kt (MIT, Gigi).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts
import "NoticeContext.js" as NoticeContext

RowLayout {
    id: split
    required property var bridge
    required property var note
    required property string owner
    required property color tint
    required property color muted
    signal profile(string key)
    signal returnToAmount()
    property var recipients: []
    property int serial: 0
    property bool loading: false
    readonly property string source: owner && note?.original?.tags?.some(tag => tag[0] === "zap")
        ? owner + "/" + note.id : ""
    readonly property string title: {
        if (!source) return ""
        const part = strip.activeFocus ? recipients[strip.currentIndex] : null
        if (!part) return qsTr("Zap split")
        const person = backend.profile.splitPeople?.[part.pubkey]
        return NoticeContext.profileName(part.pubkey, person?.name) + " · " + part.percentage
    }
    readonly property bool valid: !source || recipients.length > 0
    visible: !!source
    spacing: 2
    Layout.preferredHeight: 54
    onSourceChanged: {
        ++serial
        if (recipients.length) backend.requestSplitProfiles([])
        recipients = []
        loading = !!source
        if (!loading) return
        bridge.send({action: "previewSplit", ticket: serial, owner,
            row: {id: note.id, author: note.author, kind: note.kind, original: note.original}})
    }
    Connections {
        target: split.bridge
        function onResult(data) {
            const result = data.splitPreview
            if (!split.loading || !result || result.ticket !== split.serial || result.owner !== split.owner || result.id !== split.note.id) return
            split.loading = false
            split.recipients = result.recipients
            if (split.recipients.length)
                backend.requestSplitProfiles(split.recipients.map(part => part.pubkey))
        }
    }

    ControlsImpl.IconImage {
        Layout.preferredWidth: 16
        Layout.preferredHeight: 16
        Layout.leftMargin: 4
        Layout.rightMargin: 4
        source: "qrc:/icons/zap-split.svg"
        color: split.muted
        Accessible.name: qsTr("Zap split")
        HoverHandler { id: hover }
        ToolTip.visible: hover.hovered
        ToolTip.text: qsTr("Select a zap recipient") + " (Alt+S)"
    }
    Label {
        Layout.fillWidth: true
        visible: !split.recipients.length
        text: split.loading ? qsTr("Checking split…") : qsTr("This post has an invalid zap split.")
        color: split.muted
        wrapMode: Text.Wrap
    }
    Shortcut {
        sequence: "Alt+S"
        enabled: split.visible && split.enabled && split.recipients.length > 0
        onActivated: {
            if (strip.activeFocus) split.returnToAmount()
            else {
                if (strip.currentIndex < 0) strip.currentIndex = 0
                strip.forceActiveFocus(Qt.ShortcutFocusReason)
                strip.positionViewAtIndex(strip.currentIndex, ListView.Contain)
            }
        }
    }
    ListView {
        id: strip
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: count > 0
        orientation: ListView.Horizontal
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.horizontal: ScrollIndicator {}
        model: split.recipients
        activeFocusOnTab: true
        keyNavigationEnabled: true
        highlightMoveDuration: 100
        Keys.onReturnPressed: (currentItem as AbstractButton)?.click()
        Keys.onEnterPressed: (currentItem as AbstractButton)?.click()
        Keys.onDownPressed: split.returnToAmount()
        Keys.onEscapePressed: split.returnToAmount()
        WheelHandler {
            target: null
            onWheel: event => {
                const delta = event.pixelDelta.y || event.angleDelta.y / 2
                strip.contentX = Math.max(0, Math.min(strip.contentWidth - strip.width, strip.contentX - delta))
            }
        }
        delegate: AbstractButton {
            id: recipient
            required property var modelData
            required property int index
            readonly property string key: modelData.pubkey
            readonly property var person: backend.profile.splitPeople?.[key] || {name: NoticeContext.shortKey(key)}
            readonly property bool current: strip.activeFocus && strip.currentIndex === index
            width: Math.max(38, percentage.implicitWidth + 8)
            height: strip.height
            focusPolicy: Qt.NoFocus
            Accessible.name: NoticeContext.profileName(key, person.name) + " · " + modelData.percentage
            Accessible.selected: current
            ToolTip.visible: hovered && !current
            ToolTip.delay: 280
            ToolTip.text: Accessible.name.replace(/</g, "‹") + "  (Alt+S)"
            onClicked: split.profile(key)
            background: Rectangle {
                radius: 12
                color: recipient.hovered || recipient.current ? Qt.alpha(split.tint, 0.12) : "transparent"
                border.color: split.tint
                border.width: recipient.current ? 1 : 0
            }
            Column {
                anchors.centerIn: parent
                spacing: 2
                Avatar {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 28
                    person: recipient.person
                }
                Label {
                    id: percentage
                    // A clipped leading digit could make a share look smaller.
                    opacity: recipient.x >= strip.contentX - 1
                        && recipient.x + recipient.width <= strip.contentX + strip.width + 1 ? 1 : 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: recipient.modelData.percentage
                    font.pixelSize: 11
                    color: recipient.current ? split.tint : split.muted
                }
            }
        }
    }
}
