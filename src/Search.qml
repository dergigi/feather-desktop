pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

FocusScope {
    id: sheet
    enabled: visible
    required property IdentityDetails identityDetails
    property var mutedAccounts: backend.profile.muted || []
    signal profile(string key)
    signal submit(string query)
    signal external(string pointer)
    property string problem: ""

    property bool feed: false
    property real accountSpace: 0
    required property bool foreground
    readonly property bool running: visible && foreground
    implicitHeight: people ? 530 : body.implicitHeight
    property string selectedKey: ""
    property real savedY: 0

    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    Material.foreground: ink
    Material.accent: blue

    property bool people: false
    property string localDraft: ""
    property string onlineDraft: ""
    readonly property string query: field.text.trim()
    onQueryChanged: {
        problem = ""
        selectedKey = ""
        savedY = 0
        if (running) schedule()
    }
    readonly property bool direct: /^(#|https:\/\/gitworkshop\.dev\/(?:nevent|note)1|https:\/\/attestr\.xyz(?::443)?\/attestations\/naddr1|nostr:|(?:npub|nprofile|note|nevent|naddr|nrelay)1)/i.test(query)
    readonly property bool secret: /nsec1|ncryptsec1|nostrconnect:|bunker:|nostr\+walletconnect:|nostrwalletconnect:|\b[0-9a-f]{64}\b|\b(?:xprv|tprv|lnbc|lnurl1)|private key/i.test(query)
    // Only send name searches. Keep references, links and opaque tokens off Vertex.
    readonly property bool online: people && !direct && !secret && query.length >= 2 && query.length <= 100
        && !/[.:/\\?#&=%~]|(?:npub|nprofile|note|nevent|naddr|nrelay)1|[a-z0-9_-]{32}|^https?$|^wss?$/i.test(query)
    property string requested: ""
    readonly property bool current: running && online && requested === query
    readonly property var matches: current ? profileSearch.results.filter(p => backend.sensitive || !p.sensitive) : []
    readonly property string status: {
        if (problem) return problem
        if (secret) return qsTr("Keep private keys and connection details out of search.")
        if (people && !query) return qsTr("Profile names go to Vertex as you type.")
        if (!people || direct || query.length < 2) return ""
        if (!online) return qsTr("Use a profile name or switch to cached notes.")
        if (!current || profileSearch.busy) return ""
        if (profileSearch.error) return profileSearch.error
        return matches.length ? "" : qsTr("No matches")
    }

    function cancel() {
        delay.stop()
        if (!requested) return
        requested = ""
        profileSearch.search("")
    }
    function switchMode(people) {
        // A local draft must never become an online query by switching tabs.
        if (sheet.people !== people) {
            cancel()
            if (sheet.people) onlineDraft = secret ? "" : field.text
            else localDraft = secret ? "" : field.text
            field.text = ""
            sheet.people = people
            field.text = people ? onlineDraft : localDraft
        }
        field.forceActiveFocus()
    }
    function schedule() {
        cancel()
        if (running && online) delay.restart()
    }
    function lookup() {
        if (!running || !online || field.inputMethodComposing) return
        delay.stop()
        requested = query
        profileSearch.search(query)
    }
    function choose(key) {
        if (!current || !key) return
        rows.currentIndex = matches.findIndex(person => person.author === key)
        remember()
        profileSearch.choose(key)
        profile(key)
    }
    function accept() {
        if (!query || secret) return
        if (direct) {
            // Validate public pointers before leaving the field. Malformed
            // pointers must not silently open an empty cached search.
            problem = ""
            if (query.startsWith("#")) {
                if (/^#\S{1,128}$/.test(query)) { submit(query); return }
            } else if (/^https:/i.test(query)) {
                if (backend.isAddress(query)) { submit(query); return }
            } else {
                const raw = /^nostr:/i.test(query) ? query : "nostr:" + query
                const link = backend.incomingLink(raw)
                if (link.blocked) { problem = qsTr("Your content filters hide this link."); return }
                if (link.external) { external(link.external); return }
                if (link.key !== undefined) { submit(query); return }
            }
            problem = qsTr("Invalid or unsupported Nostr link.")
        } else if (!people) {
            submit(query)
        } else if (matches.length) {
            choose(matches[Math.max(0, rows.currentIndex)].author)
        } else if (!profileSearch.busy) lookup()
    }
    function move(step) {
        if (!rows.count) return
        rows.currentIndex = Math.max(0, Math.min(rows.count - 1, rows.currentIndex + step))
        rows.positionViewAtIndex(rows.currentIndex, ListView.Contain)
        remember()
    }
    function focusQuery() {
        if (visible) field.forceActiveFocus()
    }
    function remember() {
        if (!matches[rows.currentIndex]) return
        selectedKey = matches[rows.currentIndex].author
        savedY = rows.contentY - rows.originY
    }
    function resume() {
        if (!running || !matches.length || !selectedKey) return
        const at = matches.findIndex(person => person.author === selectedKey)
        if (at < 0) return
        rows.currentIndex = at
        rows.forceLayout()
        rows.contentY = rows.originY + Math.max(0, Math.min(savedY, rows.contentHeight - rows.height))
        rows.positionViewAtIndex(at, ListView.Contain)
    }
    onMatchesChanged: if (matches.length) Qt.callLater(resume)
    onRunningChanged: {
        if (running) schedule()
        else cancel()
    }
    onVisibleChanged: {
        if (visible) Qt.callLater(focusQuery)
        else if (secret) field.clear()
    }
    function clearSession() {
        cancel()
        field.clear()
        localDraft = ""
        onlineDraft = ""
        selectedKey = ""
        savedY = 0
        people = feed
    }
    Timer { id: delay; interval: 400; onTriggered: sheet.lookup() }

    component SearchTab: ToolButton {
        id: tab
        required property bool onlineMode
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        implicitHeight: 48
        focusPolicy: Qt.NoFocus
        text: onlineMode ? qsTr("People · Vertex") : qsTr("Cached notes")
        font.capitalization: Font.MixedCase
        checked: sheet.people === onlineMode
        Accessible.selected: checked
        Material.foreground: checked ? sheet.blue : sheet.muted
        background: Rectangle {
            radius: height / 2
            color: sheet.blue
            opacity: tab.checked ? 0.16 : tab.hovered ? 0.08 : 0
        }
        onClicked: sheet.switchMode(onlineMode)
    }

    ColumnLayout {
        anchors.fill: parent
        id: body
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            visible: !sheet.feed || !sheet.people
            Layout.rightMargin: sheet.accountSpace
            SearchTab { onlineMode: true }
            Label { text: "Tab"; color: sheet.muted; font.pixelSize: 12 }
            SearchTab { onlineMode: false }
        }
        TextField {
            id: field
            objectName: "query"
            Layout.rightMargin: sheet.accountSpace
            Layout.fillWidth: true
            implicitHeight: Math.max(52, contentHeight + 24)
            leftPadding: 48
            rightPadding: 48
            maximumLength: 8192
            selectByMouse: true
            Label {
                anchors.fill: parent
                anchors.leftMargin: field.leftPadding + 3
                anchors.rightMargin: field.rightPadding
                verticalAlignment: Text.AlignVCenter
                visible: !field.text && !field.inputMethodComposing
                text: sheet.people ? qsTr("Profile name, #tag or Nostr link") : qsTr("Cached notes, #tag, npub or note")
                color: sheet.muted
                elide: Text.ElideRight
            }
            Accessible.name: sheet.people ? qsTr("Search profiles on Vertex") : qsTr("Search cached notes")
            background: Rectangle {
                radius: height / 2
                color: "transparent"
                border.color: field.activeFocus ? sheet.blue : sheet.muted
                border.width: field.activeFocus ? 2 : 1
            }
            ToolButton {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: 48
                height: 48
                icon.source: "qrc:/icons/search.svg"
                icon.color: sheet.blue
                Accessible.name: qsTr("Search")
                focusPolicy: Qt.NoFocus
                onClicked: sheet.accept()
            }
            ToolButton {
                visible: !!field.text
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 48
                height: 48
                icon.source: "qrc:/icons/close.svg"
                icon.color: sheet.muted
                Accessible.name: qsTr("Clear search")
                focusPolicy: Qt.NoFocus
                onClicked: { field.clear(); field.forceActiveFocus() }
            }
            Keys.onTabPressed: event => {
                if (event.modifiers & Qt.ControlModifier) event.accepted = false
                else sheet.switchMode(!sheet.people)
            }
            Keys.onBacktabPressed: event => {
                if (event.modifiers & Qt.ControlModifier) event.accepted = false
                else sheet.switchMode(!sheet.people)
            }
            Keys.onDownPressed: sheet.move(1)
            Keys.onUpPressed: sheet.move(-1)
            onInputMethodComposingChanged: if (!inputMethodComposing && sheet.visible) sheet.schedule()
            onAccepted: sheet.accept()
        }
        Label {
            visible: !!text
            text: sheet.status
            textFormat: Text.PlainText
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            color: sheet.muted
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Item { visible: !sheet.people; Layout.fillHeight: true }
        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 28
            Layout.preferredHeight: 28
            visible: running
            running: (sheet.online && delay.running) || (sheet.current && profileSearch.busy)
        }
        ListView {
            id: rows
            visible: sheet.people
            onMovementEnded: sheet.remember()
            Layout.fillWidth: true
            Layout.fillHeight: true
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}
            bottomMargin: sheet.feed ? 76 : 0
            model: sheet.matches
            readonly property var selectedRow: currentItem
            Shortcut {
                sequence: "Alt+I"
                enabled: sheet.visible && !sheet.identityDetails.visible && !!rows.selectedRow?.identity?.visible && rows.selectedRow.identity.exposed
                onActivated: rows.selectedRow.identity.click()
            }
            delegate: ItemDelegate {
                readonly property IdentityBadge identity: claimBadge
                id: row
                required property var modelData
                required property int index
                readonly property bool following: !!backend.profile.following?.includes(modelData.author)
                readonly property bool muted: sheet.mutedAccounts.includes(modelData.author)
                width: rows.width - 8
                height: Math.max(64, title.implicitHeight + 20)
                padding: 12
                focusPolicy: Qt.NoFocus
                highlighted: rows.currentIndex === index
                Accessible.name: [modelData.name, modelData.nip05, muted ? qsTr("Muted") : "",
                    following ? qsTr("Following") : ""].filter(Boolean).join(", ")
                Accessible.selected: highlighted
                onClicked: sheet.choose(modelData.author)
                background: Rectangle {
                    radius: 14
                    color: sheet.blue
                    opacity: row.highlighted ? 0.16 : row.hovered ? 0.08 : 0
                }
                contentItem: RowLayout {
                    spacing: 12
                    Rectangle {
                        implicitWidth: 40
                        implicitHeight: 40
                        radius: 20
                        color: theme.light ? "#e5f4fe" : "#172d3a"
                        Text {
                            anchors.centerIn: parent
                            text: row.modelData.name.slice(0, 1).toUpperCase()
                            color: sheet.blue
                            font.pixelSize: 17
                        }
                        AvatarPicture { url: row.modelData.avatar || "" }
                    }
                    ColumnLayout {
                        id: title
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.weight: Font.Medium
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: !!text
                            text: claimBadge.label || (row.modelData.handle ? "@" + row.modelData.handle : "")
                            color: sheet.muted
                            font.pixelSize: 12
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                    }
                    ControlsImpl.IconImage {
                        visible: row.muted
                        source: "qrc:/icons/muted-person.svg"
                        color: theme.light ? "#a83838" : "#f1a4a4"
                        sourceSize: Qt.size(20, 20)
                    }
                    IdentityBadge {
                        id: claimBadge
                        compact: true
                        details: sheet.identityDetails
                        claim: row.modelData.nip05 || ""
                        author: row.modelData.author
                        exposed: sheet.running && row.y + row.height > rows.contentY && row.y < rows.contentY + rows.height
                    }
                    ControlsImpl.IconImage {
                        source: row.following ? "qrc:/icons/person-check.svg" : "qrc:/icons/person.svg"
                        color: row.following ? sheet.blue : sheet.muted
                        sourceSize: Qt.size(22, 22)
                    }
                }
            }
        }
    }
}
