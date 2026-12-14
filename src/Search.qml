pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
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
        found = []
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
    // Vertex is shared with the composer and other columns. Keep this
    // column's verified rows when another field takes over the connection.
    property var found: []
    readonly property var matches: found.filter(p => backend.sensitive || !p.sensitive)
    Connections {
        target: profileSearch
        function onChanged() {
            if (!sheet.current) return
            // A synchronous cache hit leaves the existing delegates and scroll
            // position alone. A new request means the cache entry expired.
            if (profileSearch.busy || profileSearch.error) sheet.found = []
            else if (!sheet.found.length) sheet.found = profileSearch.results.slice()
        }
    }
    readonly property string failure: current && !profileSearch.busy ? profileSearch.error : ""
    readonly property string status: {
        if (problem) return problem
        if (secret) return qsTr("Keep private keys and connection details out of search.")
        if (!people || direct || query.length < 2) return ""
        if (!online) return qsTr("Enter a profile name.")
        return ""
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
        // queryChanged can precede the dependent online binding. Check the
        // current destination in lookup() after the debounce, before sending.
        if (running && people && query.length >= 2) delay.restart()
    }
    function lookup() {
        if (!running || !online || field.inputMethodComposing) return
        delay.stop()
        requested = query
        profileSearch.search(query)
    }
    function choose(key) {
        if (!current || !key) return
        const at = matches.findIndex(person => person.author === key)
        if (at < 0) return
        rows.currentIndex = at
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
                if (backend.isSearchHashtag(query)) submit(query)
                else problem = qsTr("Enter one hashtag, such as #Madeira or #⭕.")
                return
            } else if (/^https:/i.test(query)) {
                if (backend.isAddress(query)) { submit(query); return }
            } else {
                const raw = /^nostr:/i.test(query) ? query : "nostr:" + query
                const link = backend.incomingLink(raw)
                // Explicit profile search also lets the owner inspect a muted
                // account. Its posts and unsolicited links stay filtered.
                if (link.blocked && !link.profile) { problem = qsTr("Your content filters hide this link."); return }
                if (link.external) { external(link.external); return }
                if (link.key !== undefined) { submit(query); return }
            }
            problem = qsTr("Invalid or unsupported Nostr link.")
        } else if (!people) {
            submit(query)
        } else if (matches.length) {
            choose(matches[Math.max(0, rows.currentIndex)].author)
        } else if (!profileSearch.busy) {
            if (failure) field.ToolTip.show(failure, 3500)
            lookup()
        }
    }
    function move(step) {
        if (!rows.count) return
        rows.currentIndex = Math.max(0, Math.min(rows.count - 1, rows.currentIndex + step))
        rows.positionViewAtIndex(rows.currentIndex, ListView.Contain)
        remember()
    }
    function focusQuery() {
        if (running) field.forceActiveFocus()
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
        if (!running) cancel()
        else if (found.length) lookup()
        else schedule()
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
        found = []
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
        text: onlineMode ? qsTr("People") : qsTr("Notes")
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
            SearchTab { onlineMode: false }
        }
        TextField {
            id: field
            Keys.onPressed: event => {
                if (event.matches(StandardKey.Paste) && incomingMedia.pasteFiles(false)) event.accepted = true
            }
            objectName: "query"
            Layout.rightMargin: sheet.accountSpace
            Layout.fillWidth: true
            implicitHeight: Math.max(52, contentHeight + 24)
            leftPadding: 48
            rightPadding: 48
            maximumLength: 8192
            selectByMouse: true
            Accessible.name: sheet.people ? qsTr("Search profiles, hashtags, or Nostr identifiers") : qsTr("Search cached notes")
            Accessible.description: sheet.failure || (sheet.current && !profileSearch.busy && !sheet.matches.length
                ? qsTr("No matches") : sheet.people ? qsTr("Profile names go to Vertex as you type.") : "")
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
        ToolButton {
            visible: !!sheet.failure
            Layout.alignment: Qt.AlignHCenter
            Accessible.name: qsTr("Retry")
            Accessible.description: sheet.failure
            ToolTip.text: sheet.failure + " · " + Accessible.name
            ToolTip.visible: hovered || visualFocus
            icon.source: "qrc:/icons/warning.svg"
            icon.color: theme.light ? "#a83838" : "#f1a4a4"
            onClicked: {
                field.forceActiveFocus()
                sheet.accept()
            }
        }
        Item { visible: !sheet.people; Layout.fillHeight: true }
        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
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
            delegate: ProfileListRow {
                required property var modelData
                required property int index
                width: rows.width - 8
                horizontalPadding: sheet.feed ? 8 : 12
                current: rows.currentIndex === index
                highlighted: current
                person: modelData
                mutedAccount: sheet.mutedAccounts.includes(author)
                identityDetails: sheet.identityDetails
                exposed: sheet.running && y + height > rows.contentY && y < rows.contentY + rows.height
                onClicked: sheet.choose(author)
            }
        }
    }
}
