pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts
import QtQuick.Effects

Popup {
    id: sheet
    required property IdentityDetails identityDetails
    property var mutedAccounts: backend.profile.muted || []
    signal profile(string key)
    signal submit(string query)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(524, parent ? parent.width - 24 : 524)
    height: Math.min(people ? 566 : body.implicitHeight + 2 * padding, parent ? parent.height - 24 : 566)
    padding: 18
    modal: true
    focus: true
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    Material.foreground: ink
    Material.accent: blue

    property bool people: false
    property string localDraft: ""
    property string onlineDraft: ""
    readonly property string query: field.text.trim()
    onQueryChanged: if (visible) schedule()
    readonly property bool direct: /^(#|https:\/\/gitworkshop\.dev\/(?:nevent|note)1|https:\/\/attestr\.xyz(?::443)?\/attestations\/naddr1|nostr:|(?:npub|nprofile|note|nevent|naddr|nrelay)1)/i.test(query)
    readonly property bool secret: /nsec1|ncryptsec1|nostrconnect:|bunker:|nostr\+walletconnect:|nostrwalletconnect:|\b[0-9a-f]{64}\b|\b(?:xprv|tprv|lnbc|lnurl1)|private key/i.test(query)
    // Only send name searches. Keep references, links and opaque tokens off Vertex.
    readonly property bool online: people && !direct && !secret && query.length >= 2 && query.length <= 100
        && !/[.:/\\?#&=%~]|(?:npub|nprofile|note|nevent|naddr|nrelay)1|[a-z0-9_-]{32}|^https?$|^wss?$/i.test(query)
    property string requested: ""
    readonly property bool current: visible && online && requested === query
    readonly property var matches: current ? profileSearch.results.filter(p => backend.sensitive || !p.sensitive) : []
    readonly property string status: {
        if (secret) return qsTr("Keep private keys and connection details out of search.")
        if (people && !query) return qsTr("Profile names go to Vertex as you type.")
        if (!people || direct || query.length < 2) return ""
        if (!online) return qsTr("Use a profile name or switch to cached notes.")
        if (!current || profileSearch.busy) return ""
        if (profileSearch.error) return profileSearch.error
        return matches.length ? "" : qsTr("No matches")
    }

    function show(people) {
        sheet.people = people
        field.text = people ? onlineDraft : localDraft
        open()
        schedule()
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
        if (visible && people && query.length >= 2) delay.restart()
    }
    function lookup() {
        if (!visible || !online || field.inputMethodComposing) return
        delay.stop()
        requested = query
        profileSearch.search(query)
    }
    function choose(key) {
        if (!current || !key) return
        profileSearch.choose(key)
        close()
        profile(key)
    }
    function accept() {
        if (!query || secret) return
        if (!people || direct) {
            const value = query
            close()
            submit(value)
        } else if (matches.length) {
            choose(matches[Math.max(0, rows.currentIndex)].author)
        } else if (!profileSearch.busy) lookup()
    }
    function move(step) {
        if (!rows.count) return
        rows.currentIndex = Math.max(0, Math.min(rows.count - 1, rows.currentIndex + step))
        rows.positionViewAtIndex(rows.currentIndex, ListView.Contain)
    }
    onOpened: field.forceActiveFocus()
    onAboutToHide: cancel()
    onClosed: {
        if (people) onlineDraft = secret ? "" : field.text
        else localDraft = secret ? "" : field.text
        field.text = ""
    }
    function clearSession() {
        close()
        field.text = ""
        localDraft = ""
        onlineDraft = ""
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

    contentItem: ColumnLayout {
        id: body
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            SearchTab { onlineMode: true }
            Label { text: "Tab"; color: sheet.muted; font.pixelSize: 12 }
            SearchTab { onlineMode: false }
        }
        TextField {
            id: field
            objectName: "query"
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
            Keys.onTabPressed: sheet.switchMode(!sheet.people)
            Keys.onBacktabPressed: sheet.switchMode(!sheet.people)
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
            Layout.fillWidth: true
            Layout.fillHeight: true
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}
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
                        Image {
                            anchors.fill: parent
                            source: row.modelData.avatar ? backend.imageSource(row.modelData.avatar) : ""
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
                        Rectangle { id: mask; anchors.fill: parent; radius: 20; visible: false; layer.enabled: true }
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
                        exposed: sheet.visible && row.y + row.height > rows.contentY && row.y < rows.contentY + rows.height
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
