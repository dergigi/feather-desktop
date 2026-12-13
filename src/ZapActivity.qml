pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

Column {
    id: root
    required property var zap
    required property ListView viewport
    required property Item delegateItem
    required property bool foreground
    required property var note
    signal profile(string key)
    signal thread(string id)
    signal address(string value)

    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color wash: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property color accent: zap.nutzap ? "#c084fc" : "#ffb300"
    readonly property string amount: zap.amount ? zap.amount + " " + zap.unit : ""
    spacing: 8

    component Party: AbstractButton {
        id: party
        required property bool recipient
        readonly property string key: (recipient ? root.zap.recipient : root.zap.sender) || ""
        readonly property var person: (recipient ? root.zap.recipientPerson : root.zap.senderPerson) || ({})
        readonly property string label: !key ? qsTr("Anonymous") : person.name || key.slice(0, 8) + "…"
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.minimumWidth: 36
        verticalPadding: 5
        enabled: !!key
        Accessible.name: label
        ToolTip.visible: hovered || visualFocus
        ToolTip.text: label
        onClicked: root.profile(key)
        background: Rectangle {
            radius: height / 2
            color: party.hovered || party.visualFocus ? root.wash : "transparent"
        }
        contentItem: RowLayout {
            layoutDirection: party.recipient ? Qt.RightToLeft : Qt.LeftToRight
            spacing: 6
            Rectangle {
                implicitWidth: 36
                implicitHeight: 36
                radius: 18
                color: root.wash
                Text {
                    anchors.centerIn: parent
                    text: party.key ? party.label.slice(0, 1).toUpperCase() : "?"
                    textFormat: Text.PlainText
                    color: root.blue
                }
                Image {
                    anchors.fill: parent
                    source: party.key && party.person.avatar ? backend.imageSource(party.person.avatar) : ""
                    asynchronous: true
                    sourceSize: Qt.size(96, 96)
                    fillMode: Image.PreserveAspectCrop
                    layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && status === Image.Ready
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: mask
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1
                    }
                }
                Rectangle { id: mask; anchors.fill: parent; radius: 18; visible: false; layer.enabled: true }
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: party.label
                textFormat: Text.PlainText
                elide: Text.ElideRight
                horizontalAlignment: party.recipient ? Text.AlignRight : Text.AlignLeft
                font.weight: Font.Medium
                color: root.ink
            }
        }
    }

    NoteTimestamp {
        width: root.width
        viewport: root.viewport
        delegateItem: root.delegateItem
        foreground: root.foreground
        seconds: root.note.time || 0
        eventId: root.note.id
        font.pixelSize: 13
    }
    RowLayout {
        width: root.width
        spacing: 8
        Party { recipient: false }
        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.minimumWidth: 24
            implicitHeight: 44
            Accessible.role: Accessible.StaticText
            Accessible.name: (root.zap.nutzap ? qsTr("Nutzap") : qsTr("Zap")) + " " + root.amount
            ToolTip.visible: hint.hovered
            ToolTip.text: root.zap.nutzap ? qsTr("Proof face value") : qsTr("Invoice amount")
            HoverHandler { id: hint }
            RowLayout {
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width)
                spacing: 4
                ToolButton {
                    implicitWidth: 24
                    implicitHeight: 24
                    padding: 0
                    enabled: false
                    Accessible.ignored: true
                    icon.source: "qrc:/icons/bolt.svg"
                    icon.width: 24
                    icon.height: 24
                    icon.color: root.accent
                    background: null
                }
                Text {
                    visible: !!root.amount
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: root.amount
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.weight: Font.DemiBold
                    color: root.accent
                }
            }
        }
        Party { recipient: true }
    }
    Text {
        width: root.width
        text: root.zap.caption || ""
        visible: !!text
        color: root.ink
        textFormat: Text.PlainText
        maximumLineCount: 4
        elide: Text.ElideRight
        wrapMode: Text.Wrap
    }
    AbstractButton {
        id: target
        visible: !!root.zap.id || !!root.zap.address
        width: root.width
        padding: 12
        Accessible.name: root.zap.excerpt || qsTr("Open referenced post")
        onClicked: root.zap.id ? root.thread(root.zap.id) : root.address(root.zap.address)
        background: Rectangle {
            radius: 14
            color: root.wash
            border.width: target.hovered || target.visualFocus ? 1 : 0
            border.color: root.blue
        }
        contentItem: Column {
            spacing: 4
            Text {
                width: parent.width
                visible: !!text
                text: root.zap.targetName || ""
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                color: root.ink
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: root.zap.excerpt || qsTr("Open referenced post")
                textFormat: Text.PlainText
                color: root.zap.excerpt ? root.ink : root.blue
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
        }
    }
}
