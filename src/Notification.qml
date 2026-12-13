pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Effects
import QtQuick.Layouts

ItemDelegate {
    id: row
    required property var note
    required property ListView viewport
    required property Item delegateItem
    required property bool foreground
    required property Component controls
    required property bool expanded
    signal reveal()
    signal activate()
    signal profile(string key)

    readonly property string type: note.notification || ""
    readonly property bool payment: type === "zap"
    // A receipt's signer is not the person who sent the payment.
    readonly property string actor: (payment ? note.zap?.sender : note.author) || ""
    readonly property string name: actor && note.name ? note.name : qsTr("Anonymous")
    readonly property string activity: type === "reply" ? qsTr("Reply") : type === "mention" ? qsTr("Mention")
        : type === "reaction" ? qsTr("Reaction") : type === "repost" ? qsTr("Repost")
        : note.kind === 9321 ? qsTr("Nutzap") : qsTr("Zap")
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color tint: !payment ? blue : note.kind === 9321 ? "#c084fc" : "#ffb300"
    readonly property string reaction: type === "reaction" ? note.reaction || "♥" : ""
    readonly property string preview: {
        let source = payment ? note.zap?.comment || note.excerpt
            : type === "reaction" || type === "repost" ? note.excerpt : note.title || note.text || note.excerpt
        if (!source) return ""
        if (type === "reply" || type === "mention" || payment) {
            for (const url of (note.photos || []).concat([note.clip, note.audio])) {
                if (url) source = source.replace(url, "")
            }
        }
        // Resolve long references before limiting the two-line preview.
        return source.replace(/\uFFFC/g, "").replace(/nostr:(npub|nprofile|nevent|note|naddr)1[a-z0-9]+/gi, (token, kind) => {
            const short = token.slice(6, 19) + "…"
            if (/^(npub|nprofile)$/i.test(kind)) return "@" + (note.mentions?.[token] || short)
            const quote = note.quotes?.find(entry => entry.token === token)
            if (!quote) return "↗ " + short
            return "↗ @" + quote.name + (quote.text ? " · " + quote.text.slice(0, 120) : "")
        }).replace(/\s+/g, " ").trim().slice(0, 400)
    }

    leftPadding: 24
    rightPadding: 24
    topPadding: 12
    bottomPadding: 12
    focusPolicy: Qt.NoFocus
    Accessible.name: [activity, reaction, name, amount.text, preview, timestamp.text].filter(Boolean).join(", ")
    onClicked: activate()
    onPressAndHold: reveal()
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: row.reveal() }
    background: Rectangle {
        color: row.hovered ? (theme.light ? "#f0f9ff" : "#172d3a") : "transparent"
        Rectangle {
            anchors.bottom: parent.bottom
            x: 24
            width: parent.width - 48
            height: 1
            color: row.muted
            opacity: 0.18
        }
    }
    contentItem: RowLayout {
        spacing: 10
        Item {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            ControlsImpl.IconImage {
                anchors.centerIn: parent
                visible: !row.reaction && row.type !== "mention"
                source: row.payment ? "qrc:/icons/bolt.svg"
                    : row.type === "repost" ? "qrc:/icons/repost.svg" : "qrc:/icons/chat.svg"
                color: row.tint
                sourceSize: Qt.size(22, 22)
            }
            Text {
                anchors.centerIn: parent
                visible: !custom.visible && (row.type === "mention" || !!row.reaction)
                width: parent.width
                text: row.type === "mention" ? "@" : row.reaction === "+" ? "♥" : row.reaction.slice(0, 16)
                color: text === "♥" ? "#ff8a00" : row.tint
                font.pixelSize: 21
                minimumPixelSize: 13
                fontSizeMode: Text.HorizontalFit
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
            }
            Image {
                id: custom
                anchors.centerIn: parent
                width: 22
                height: 22
                source: row.note.reactionImage ? backend.imageSource(row.note.reactionImage) : ""
                asynchronous: true
                sourceSize: Qt.size(72, 72)
                visible: status === Image.Ready && implicitWidth > 1
                fillMode: Image.PreserveAspectFit
            }
        }
        ToolButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            padding: 2
            focusPolicy: Qt.NoFocus
            background: null
            Accessible.name: qsTr("Open %1’s profile").arg(row.name)
            Accessible.ignored: !row.actor
            onPressAndHold: row.reveal()
            onClicked: row.actor ? row.profile(row.actor) : row.activate()
            contentItem: Rectangle {
                radius: 18
                color: theme.light ? "#e5f4fe" : "#172d3a"
                Text {
                    anchors.centerIn: parent
                    text: row.name.slice(0, 1).toUpperCase()
                    color: row.blue
                    font.pixelSize: 16
                }
                Image {
                    anchors.fill: parent
                    source: row.actor && row.note.avatar ? backend.imageSource(row.note.avatar) : ""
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
        }
        Loader {
            active: row.expanded
            visible: active
            sourceComponent: row.controls
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 3
            Text {
                Layout.fillWidth: true
                text: row.name
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: row.ink
                font.weight: Font.DemiBold
            }
            Text {
                id: amount
                Layout.fillWidth: true
                visible: !!text
                text: row.payment && row.note.zap?.amount ? row.note.zap.amount + " " + row.note.zap.unit : ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: row.tint
                font.weight: Font.Medium
                font.pixelSize: 13
            }
            Text {
                Layout.fillWidth: true
                visible: !!text
                text: row.preview
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: row.muted
                font.pixelSize: 13
            }
        }
        NoteTimestamp {
            id: timestamp
            viewport: row.viewport
            delegateItem: row.delegateItem
            foreground: row.foreground
            seconds: row.note.time || 0
            eventId: row.note.id
            font.pixelSize: 12
        }
    }
}
