pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

ColumnLayout {
    id: picker
    required property IdentityDetails identityDetails
    required property TextArea editor
    required property color accent
    required property bool available
    signal warn(string message)
    property string requested: ""
    property int editedAt: -1
    function edited() {
        // Check the final cursor position after Qt has applied the edit.
        editedAt = -1
        Qt.callLater(arm)
    }
    function arm() {
        if (available && editor.activeFocus) editedAt = editor.cursorPosition
    }
    readonly property string query: {
        if (!available || editedAt !== editor.cursorPosition || !editor.activeFocus || !Window.active || editor.inputMethodComposing
            || editor.selectionStart !== editor.selectionEnd) return ""
        const before = editor.text.slice(0, editor.cursorPosition)
        const token = before.match(/(?:^|\s)@([^\s@]{2,100})$/u)
        if (!token || draftMentions.atLabel(editor.textDocument, editor.cursorPosition - token[1].length) || /[.:/\\?#&=%~]|(?:nsec|ncryptsec|npub|note|nevent|nprofile|naddr|nrelay|lnurl)1|xprv|tprv|lnbc|[a-z0-9_-]{32}|^https?$|^wss?$/i.test(token[1])) return ""
        return token[1]
    }
    readonly property bool current: !!query && query === requested
    readonly property var matches: current ? profileSearch.results.filter(person =>
        !backend.profile.muted?.includes(person.author) && (backend.sensitive || !person.sensitive)).slice(0, 5) : []
    readonly property bool searching: !!query && (!current || profileSearch.busy)
    readonly property string failure: current && !profileSearch.busy ? profileSearch.error : ""
    readonly property string status: searching ? qsTr("Searching Vertex…") : failure
        || (current && !matches.length ? qsTr("No matches") : "")
    visible: searching || !!failure || matches.length > 0
    spacing: 2
    onQueryChanged: {
        delay.stop()
        if (requested) {
            requested = ""
            profileSearch.search("")
        }
        if (query) delay.restart()
    }
    Timer {
        id: delay
        interval: 350
        onTriggered: {
            if (!picker.query) return
            picker.requested = picker.query
            profileSearch.search(picker.query)
        }
    }
    function choose(person) {
        if (!current || !person) return
        const end = editor.cursorPosition
        const start = end - query.length - 1
        profileSearch.choose(person.author)
        const pos = draftMentions.insert(editor.textDocument, start, end, person, accent)
        if (pos < 0) { warn(qsTr("Couldn't add this mention.")); return }
        editedAt = -1
        editor.cursorPosition = pos
        editor.forceActiveFocus()
    }
    function handle(event) {
        if (!query || event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
        if (event.key === Qt.Key_Escape) editedAt = -1
        else if (!matches.length) return
        else if (event.key === Qt.Key_Down) people.incrementCurrentIndex()
        else if (event.key === Qt.Key_Up) people.decrementCurrentIndex()
        else if ([Qt.Key_Tab, Qt.Key_Return, Qt.Key_Enter].includes(event.key)) choose(matches[people.currentIndex])
        else return
        event.accepted = true
    }
    BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: 20
        Layout.preferredHeight: 20
        visible: running
        running: picker.searching
        Accessible.name: picker.status
    }
    ToolButton {
        id: errorInfo
        Layout.alignment: Qt.AlignHCenter
        visible: !!picker.failure
        focusPolicy: Qt.NoFocus
        icon.source: "qrc:/icons/info.svg"
        icon.color: picker.accent
        Accessible.name: picker.failure
        ToolTip.text: picker.failure
        ToolTip.visible: hovered
        onClicked: ToolTip.show(picker.failure, 3500)
        Shortcut {
            sequence: "Alt+I"
            enabled: errorInfo.visible
            onActivated: errorInfo.click()
        }
    }
    ListView {
        id: people
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(42 * count, Math.max(50, picker.parent.height * 0.43))
        visible: !!count
        model: picker.matches
        clip: true
        keyNavigationWraps: true
        boundsBehavior: Flickable.StopAtBounds
        readonly property var selectedRow: currentItem
        Shortcut {
            sequence: "Alt+I"
            enabled: picker.visible && !picker.identityDetails.visible && !!people.selectedRow?.identity?.visible && people.selectedRow.identity.exposed
            onActivated: people.selectedRow.identity.click()
        }
        delegate: ItemDelegate {
            readonly property IdentityBadge identity: claimBadge
            id: row
            required property int index
            required property var modelData
            width: people.width
            height: 42
            padding: 5
            highlighted: ListView.isCurrentItem
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Mention %1").arg(modelData.name)
            onClicked: picker.choose(modelData)
            background: Rectangle {
                radius: 10
                color: picker.accent
                opacity: row.highlighted ? 0.16 : row.hovered ? 0.08 : 0
            }
            contentItem: RowLayout {
                spacing: 10
                Avatar { person: row.modelData; Layout.preferredWidth: 32; Layout.preferredHeight: 32 }
                Label {
                    Layout.fillWidth: true
                    text: row.modelData.name
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.weight: Font.Medium
                }
                IdentityBadge {
                    id: claimBadge
                    compact: true
                    details: picker.identityDetails
                    claim: row.modelData.nip05 || ""
                    author: row.modelData.author
                    exposed: picker.visible && row.y + row.height > people.contentY && row.y < people.contentY + people.height
                }
                ControlsImpl.IconImage {
                    readonly property bool following: !!backend.profile.following?.includes(row.modelData.author)
                    source: following ? "icons/person-check.svg" : "icons/person.svg"
                    color: following ? picker.accent : theme.light ? "#647582" : "#a8bac6"
                    sourceSize: Qt.size(18,18)
                    Accessible.name: following ? qsTr("Following") : qsTr("Not following")
                }
            }
        }
    }
}
