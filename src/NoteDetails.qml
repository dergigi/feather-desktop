pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Column {
    id: panel
    required property var note
    signal profile(string key)
    signal copyRelay(string relay)

    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property var relays: (note.relays || []).slice(0, 12)
    readonly property string client: (note.client || "").trim().slice(0, 128)
    readonly property int perPage: 6
    property int page: 0
    readonly property string noteId: note.id || ""
    onNoteIdChanged: page = 0
    spacing: 2

    // Receipt amounts are decimal strings in sats. Sum the digits directly,
    // preserving fractional sats even when the total exceeds JS integer precision.
    function sum(left, right) {
        const a = left.split("."), b = String(right).split(".")
        const af = a[1] || "", bf = b[1] || ""
        const scale = Math.max(af.length, bf.length)
        const x = String(a[0] + af + "0".repeat(scale - af.length))
        const y = String(b[0] + bf + "0".repeat(scale - bf.length))
        let result = "", carry = 0
        for (let i = 1; i <= Math.max(x.length, y.length) || carry; i++) {
            const n = carry + Number(x[x.length - i] || 0) + Number(y[y.length - i] || 0)
            result = String(n % 10) + result
            carry = Math.floor(n / 10)
        }
        if (!scale) return result
        const fraction = result.slice(-scale).replace(/0+$/, "")
        return result.slice(0, -scale) + (fraction ? "." + fraction : "")
    }
    function senders(entries) {
        const unique = Object.create(null)
        const ordered = []
        for (const entry of entries) {
            const key = entry.author || ""
            if (!unique[key]) {
                unique[key] = key ? Object.assign({}, entry) : {name: qsTr("Anonymous")}
                ordered.push(unique[key])
            }
            unique[key].total = sum(unique[key].total || "0", entry.amount || "0")
        }
        return ordered
    }
    readonly property var reactions: {
        const byEmoji = Object.create(null)
        const ordered = []
        for (const entry of note.details?.reactions || []) {
            const emoji = !entry.text || entry.text === "+" ? "🧡" : entry.text
            const key = JSON.stringify([entry.text || "", entry.image || ""])
            if (!byEmoji[key]) {
                byEmoji[key] = {emoji, image: entry.image, entries: []}
                ordered.push(byEmoji[key])
            }
            byEmoji[key].entries.push(entry)
        }
        return ordered
    }
    readonly property int pages: Math.ceil(reactions.length / perPage)
    onPagesChanged: page = Math.max(0, Math.min(page, pages - 1))
    readonly property var groups: {
        const result = []
        const splits = note.splits || []
        if (splits.length) result.push({icon: "project", label: qsTr("Zap split"), people: splits.slice(0, 64)})
        const reposts = note.details?.reposts || []
        if (reposts.length) result.push({icon: "repost", label: qsTr("Reposts"), people: reposts})
        for (const reaction of reactions.slice(page * perPage, (page + 1) * perPage))
            result.push({label: reaction.emoji, image: reaction.image, people: reaction.entries})
        const zaps = note.details?.zaps || []
        if (zaps.length) result.push({icon: "bolt", label: qsTr("Zaps"), people: senders(zaps)})
        return result
    }

    component Strip: ListView {
        id: rail
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.horizontal: ScrollBar { height: 3 }
        WheelHandler {
            enabled: rail.contentWidth > rail.width
            onWheel: event => {
                const delta = event.pixelDelta.y || event.angleDelta.y / 2
                rail.contentX = Math.max(rail.originX, Math.min(rail.originX + rail.contentWidth - rail.width,
                                                                 rail.contentX - delta))
            }
        }
    }

    Repeater {
        model: panel.groups.length
        delegate: RowLayout {
            id: group
            required property int index
            readonly property var dataRow: panel.groups[index] || {people: []}
            width: panel.width
            spacing: 4
            Item {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                Accessible.name: group.dataRow.label || ""
                ControlsImpl.IconImage {
                    anchors.centerIn: parent
                    visible: !!group.dataRow.icon
                    source: visible ? "qrc:/icons/" + group.dataRow.icon + ".svg" : ""
                    color: panel.muted
                    sourceSize: Qt.size(16, 16)
                }
                Image {
                    id: custom
                    anchors.centerIn: parent
                    width: 18
                    height: 18
                    asynchronous: true
                    fillMode: Image.PreserveAspectFit
                    sourceSize: Qt.size(64, 64)
                    source: group.dataRow.image ? backend.imageSource(group.dataRow.image) : ""
                    visible: status === Image.Ready && implicitWidth > 1
                }
                Text {
                    anchors.centerIn: parent
                    visible: !group.dataRow.icon && !custom.visible
                    text: group.dataRow.label || ""
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    width: parent.width
                    elide: Text.ElideRight
                    font.pixelSize: 15
                    color: panel.muted
                }
            }
            Strip {
                id: strip
                Layout.fillWidth: true
                Layout.preferredHeight: group.dataRow.icon === "bolt" || group.dataRow.icon === "project" ? 50 : 36
                model: group.dataRow.people.length
                delegate: ToolButton {
                    id: participant
                    required property int index
                    readonly property var actor: group.dataRow.people[index] || ({})
                    readonly property string value: actor.percentage || actor.total || ""
                    readonly property string label: [actor.name, actor.total ? qsTr("%1 sats").arg(value) : value]
                        .filter(Boolean).join(" · ")
                    height: strip.height
                    width: Math.max(value ? 40 : 36, caption.implicitWidth + 8)
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    Accessible.name: label
                    Accessible.role: actor.author ? Accessible.Button : Accessible.StaticText
                    ToolTip.visible: hovered
                    ToolTip.text: label.replace(/[<>]/g, "")
                    ToolTip.delay: 300
                    onClicked: if (actor.author) panel.profile(actor.author)
                    contentItem: Column {
                        topPadding: 4
                        spacing: 1
                        Avatar {
                            visible: !!participant.actor.author
                            person: participant.actor
                            width: 28
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                        ControlsImpl.IconImage {
                            visible: !participant.actor.author
                            source: "qrc:/icons/person.svg"
                            sourceSize: Qt.size(28, 28)
                            color: panel.muted
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                        Text {
                            id: caption
                            visible: !!text
                            text: participant.value
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: panel.muted
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                    }
                }
            }
        }
    }
    Row {
        visible: panel.pages > 1
        height: 32
        ToolButton {
            width: 36
            height: 32
            enabled: panel.page > 0
            icon.source: "qrc:/icons/previous.svg"
            icon.color: panel.blue
            Accessible.name: qsTr("Previous reactions")
            onClicked: --panel.page
        }
        Label {
            text: (panel.page + 1) + " / " + panel.pages
            anchors.verticalCenter: parent.verticalCenter
            color: panel.muted
            font.pixelSize: 12
        }
        ToolButton {
            width: 36
            height: 32
            enabled: panel.page + 1 < panel.pages
            icon.source: "qrc:/icons/next.svg"
            icon.color: panel.blue
            Accessible.name: qsTr("More reactions")
            onClicked: ++panel.page
        }
    }
    RowLayout {
        width: panel.width
        visible: !!panel.client || !!panel.relays.length
        spacing: 4
        ControlsImpl.IconImage {
            visible: !!panel.relays.length
            source: "qrc:/icons/storage.svg"
            sourceSize: Qt.size(16, 16)
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            color: panel.muted
            Accessible.name: qsTr("Seen on relays")
        }
        Strip {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            model: panel.relays
            delegate: ToolButton {
                id: relay
                required property string modelData
                height: 32
                focusPolicy: Qt.NoFocus
                leftPadding: 4
                rightPadding: 8
                Accessible.name: qsTr("Copy %1").arg(modelData)
                contentItem: Text {
                    text: relay.modelData.replace(/^wss?:\/\//i, "").split(/[/?#]/)[0].split("@").pop()
                    textFormat: Text.PlainText
                    color: panel.muted
                    font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: panel.copyRelay(modelData)
            }
        }
        Text {
            visible: !!panel.client
            Layout.maximumWidth: panel.relays.length ? panel.width * 0.45 : panel.width - 28
            text: panel.client
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 12
            color: panel.muted
        }
        ControlsImpl.IconImage {
            visible: !!panel.client
            source: "qrc:/icons/apps.svg"
            sourceSize: Qt.size(16, 16)
            color: panel.muted
            Accessible.name: qsTr("Posted from %1").arg(panel.client)
        }
    }
    ControlsImpl.IconImage {
        visible: !panel.groups.length && !panel.client && !panel.relays.length
        height: 28
        sourceSize: Qt.size(18, 18)
        source: "qrc:/icons/people.svg"
        fillMode: Image.PreserveAspectFit
        color: panel.muted
        Accessible.name: qsTr("No note details")
    }
}
