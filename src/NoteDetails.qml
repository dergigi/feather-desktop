pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "Clients.js" as Clients
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Column {
    id: panel
    required property var note
    required property bool current
    signal profile(string key)
    signal openApp(string address)
    readonly property var brand: Clients.lookup(client)
    function openClient() {
        if (!brand) return
        if (brand.address) openApp(brand.address)
        else Qt.openUrlExternally(brand.website)
    }
    signal copyRelay(string relay)
    signal revealRelays()
    readonly property bool canSelectRelay: relayStrip.ready
    function stepRelay(direction) { relayStrip.step(direction) }
    function copySelectedRelay() {
        relayStrip.selectRelay(Math.max(0, relayStrip.cursor))
        panel.copyRelay(relayStrip.chosen)
    }

    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property var relays: note.relays || []
    readonly property string declaredClient: (note.client || "").trim().slice(0, 128)
    readonly property bool desktop: declaredClient.toLowerCase() === "feather desktop"
    readonly property string client: desktop ? "Feather Desktop" : declaredClient
    readonly property int perPage: 6
    property int page: 0
    readonly property string noteId: note.id || ""
    onNoteIdChanged: { page = 0; if (relayStrip) relayStrip.chosen = "" }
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
                RemoteImage {
                    id: custom
                    anchors.centerIn: parent
                    width: 18
                    height: 18
                    fillMode: Image.PreserveAspectFit
                    sourceSize: Qt.size(64, 64)
                    requestUrl: group.dataRow.image ? backend.imageSource(group.dataRow.image) : ""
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
            id: relayStrip
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            // A new observation can move existing addresses down the strip.
            // Keep the address selected so copying still targets the same relay.
            property string chosen: ""
            readonly property int cursor: panel.relays.indexOf(chosen)
            readonly property bool ready: panel.current && visible && count > 0
            model: panel.relays.length
            keyNavigationEnabled: false
            function selectRelay(index) {
                chosen = panel.relays[index]
                currentIndex = index
                positionViewAtIndex(index, ListView.Contain)
                currentItem?.forceActiveFocus(Qt.ShortcutFocusReason)
                panel.revealRelays()
            }
            function step(direction) {
                const start = cursor < 0 && direction < 0 ? 0 : cursor
                selectRelay((start + direction + count) % count)
            }
            function followChoice() {
                if (ready && cursor >= 0 && cursor !== currentIndex) {
                    currentIndex = cursor
                    positionViewAtIndex(cursor, ListView.Contain)
                }
            }
            onCursorChanged: Qt.callLater(followChoice)
            delegate: ToolButton {
                id: relay
                required property int index
                readonly property string address: panel.relays[index] || ""
                readonly property bool selected: panel.current && relayStrip.cursor === index
                height: 32
                focusPolicy: panel.current ? Qt.TabFocus : Qt.NoFocus
                leftPadding: 4
                rightPadding: 8
                Accessible.name: qsTr("Copy %1").arg(address)
                Accessible.selected: selected
                ToolTip.visible: hovered || (activeFocus && selected)
                ToolTip.text: address
                ToolTip.delay: 400
                ToolTip.timeout: 2500
                onActiveFocusChanged: if (activeFocus && panel.current &&
                    (focusReason === Qt.TabFocusReason || focusReason === Qt.BacktabFocusReason)) {
                    relayStrip.chosen = address
                    panel.revealRelays()
                }
                contentItem: Text {
                    text: relay.address.replace(/^wss?:\/\//i, "").split(/[/?#]/)[0].split("@").pop()
                    textFormat: Text.PlainText
                    color: relay.selected || relay.hovered ? panel.blue : panel.muted
                    font.pixelSize: 12
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    relayStrip.chosen = address
                    panel.copyRelay(address)
                }
            }
        }
        ToolButton {
            id: badge
            visible: !!panel.client
            enabled: !!panel.brand
            focusPolicy: enabled && panel.current ? Qt.TabFocus : Qt.NoFocus
            Layout.maximumWidth: panel.width * (panel.desktop ? 0.75 : 0.45)
            Layout.preferredHeight: Math.max(32, clientLabel.implicitHeight + 2 * padding)
            padding: 4
            readonly property color ink: hovered || activeFocus ? panel.blue : panel.muted
            Accessible.name: qsTr("Posted from %1").arg(panel.client)
            ToolTip.visible: hovered || activeFocus
            ToolTip.delay: 350
            ToolTip.text: (panel.brand?.address ? qsTr("Open app in Feather") : panel.brand?.website || "") + "  (Alt+A)"
            onClicked: panel.openClient()
            onActiveFocusChanged: if (activeFocus) panel.revealRelays()
            contentItem: RowLayout {
                spacing: 8
                Text {
                    id: clientLabel
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: panel.client
                    textFormat: Text.PlainText
                    wrapMode: panel.desktop ? Text.Wrap : Text.NoWrap
                    maximumLineCount: panel.desktop ? 2 : 1
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: badge.ink
                }
                ControlsImpl.IconImage {
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    source: panel.brand ? "qrc:/clients/" + panel.brand.icon : "qrc:/icons/apps.svg"
                    sourceSize: Qt.size(32, 32)
                    fillMode: Image.PreserveAspectFit
                    color: panel.brand?.monochrome === false ? "transparent" : badge.ink
                    opacity: panel.brand?.monochrome === false ? 0.65 : 1
                }
            }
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
