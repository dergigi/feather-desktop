pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Effects

Popup {
    id: sheet
    property bool sensitive: false
    property var mutedAccounts: backend.profile.muted || []
    required property ListEdits edits
    signal edit(int kind, string tag, string target, bool add, string label)
    signal unlock(var event)
    signal profile(string key)
    signal hashtag(string tag)
    signal toggleSensitive(bool show)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(500, parent ? parent.width - 24 : 500)
    height: Math.min(624, parent ? parent.height - 24 : 624)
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

    readonly property var tabs: [
        {key: "following", kind: 3, tag: "p", icon: "person-check", label: qsTr("Following")},
        {key: "hashtags", kind: 10015, tag: "t", icon: "hashtag", label: qsTr("Hashtags")},
        {key: "muted", kind: 10000, tag: "p", icon: "muted-person", label: qsTr("Muted accounts")},
        {key: "words", kind: 10000, tag: "word", icon: "muted-word", label: qsTr("Muted words")}
    ]
    property int index: 0
    readonly property var tab: tabs[index]
    readonly property bool accounts: tab.tag === "p"
    readonly property bool muting: tab.key === "muted"
    readonly property color moderation: theme.light ? "#a83838" : "#f1a4a4"
    readonly property bool hashtags: tab.tag === "t"
    readonly property var dataModel: visible ? backend.profile : ({})
    readonly property var locked: (dataModel.locked || []).find(event =>
        event.kind === tab.kind || (tab.kind === 10000 && event.kind === 30000))
    readonly property var entries: {
        const people = {}
        if (accounts) {
            for (const person of dataModel.people || []) people[person.author] = person
        }
        if (!visible) return []
        const values = muting ? mutedAccounts : tab.key === "following" ? edits.following
            : tab.key === "words" ? edits.words : dataModel[tab.key] || []
        return values.map(key => {
            const person = people[key]
            const shortKey = key.slice(0, 8) + "…" + key.slice(-6)
            const label = accounts ? person?.name || shortKey : hashtags ? "#" + key : key
            const detail = person?.handle ? "@" + person.handle : label === shortKey ? "" : shortKey
            return {key, label, detail: accounts ? detail : "", avatar: person?.avatar || ""}
        })
    }
    readonly property string query: {
        const text = field.text.trim().toLowerCase()
        return hashtags ? text.replace(/^#/, "") : text
    }
    readonly property var filtered: query ? entries.filter(e =>
        e.label.toLowerCase().includes(query) || e.detail.toLowerCase().includes(query) || e.key.includes(query)) : entries
    // A profile update changes labels, but should not reset the scroll position.
    readonly property string ordering: JSON.stringify(filtered.map(entry => entry.key))
    onOrderingChanged: if (visible) refresh.restart()
    onVisibleChanged: {
        if (visible) refresh.restart()
        else { refresh.stop(); backend.requestContacts([]) }
    }
    Timer {
        id: refresh
        interval: 150
        onTriggered: {
            const index = Math.max(0, rows.indexAt(1, rows.contentY + 1))
            if (sheet.visible && sheet.muting) {
                // Reader can resolve cached mutes locally. Never send the private
                // list as a relay filter, even for the window currently in view.
                const end = rows.indexAt(1, rows.contentY + rows.height - 1)
                const last = end < 0 ? rows.count : end + 1
                const list = sheet.dataModel.lists?.["10000"] || sheet.dataModel.lists?.["30000"]
                const publicKeys = new Set((list?.tags || []).filter(t => t[0] === "p").map(t => t[1]))
                backend.requestContacts(sheet.filtered.slice(index, Math.min(last, index + 24))
                    .map(entry => entry.key).filter(key => publicKeys.has(key) && sheet.dataModel.following?.includes(key)))
                return
            }
            const from = Math.max(0, Math.floor(index / 24) * 24 - 8)
            backend.requestContacts(sheet.visible && sheet.tab.key === "following"
                ? sheet.filtered.slice(from, from + 48).map(entry => entry.key) : [])
        }
    }
    readonly property bool canAdd: !accounts && !locked && query.length > 0 && !/nsec1/i.test(query)
        && (!hashtags || (query.length <= 128 && !/^#|\s/.test(query)))
        && !filtered.some(e => e.key.toLowerCase() === query)

    function show(tab) {
        select(Math.max(0, tabs.findIndex(t => t.key === tab)))
        open()
    }
    function select(i) {
        field.clear()
        index = i
        rows.positionViewAtBeginning()
        field.forceActiveFocus()
    }
    function visit(entry) {
        if (!entry || tab.tag === "word") return
        close()
        if (accounts) profile(entry.key)
        else hashtag(entry.key)
    }
    function change(target, add, label) {
        if (locked) return
        if (tab.tag === "word" || tab.key === "following") {
            if (edits.enqueue(tab.kind, tab.tag, target, add, label) && add) {
                field.clear()
                field.forceActiveFocus()
            }
            return
        }
        if (!muting) close()
        edit(tab.kind, tab.tag, target, add, label)
    }
    function addEntry() {
        if (canAdd) change(query, true, hashtags ? "#" + query : query)
    }
    onOpened: field.forceActiveFocus()
    onClosed: field.clear()

    Shortcut { enabled: sheet.visible; sequence: "Ctrl+Tab"; onActivated: sheet.select((sheet.index + 1) % sheet.tabs.length) }
    Shortcut { enabled: sheet.visible; sequence: "Ctrl+Shift+Tab"; onActivated: sheet.select((sheet.index + sheet.tabs.length - 1) % sheet.tabs.length) }
    Shortcut { enabled: sheet.visible; sequence: "Ctrl+F"; onActivated: { field.forceActiveFocus(); field.selectAll() } }
    Shortcut { enabled: sheet.visible && sheet.canAdd; sequences: ["Ctrl+Return", "Ctrl+Enter"]; onActivated: sheet.addEntry() }

    component ActionIcon: ToolButton {
        required property string glyph
        required property string label
        property string description: label
        implicitWidth: 48
        implicitHeight: 48
        icon.source: "qrc:/icons/" + glyph + ".svg"
        icon.width: 22
        icon.height: 22
        icon.color: glyph === "muted-person" ? sheet.moderation : hovered || checked || visualFocus ? sheet.blue : sheet.muted
        Accessible.name: description
        ToolTip.text: label
        ToolTip.delay: 350
        ToolTip.visible: hovered || visualFocus
        background: Rectangle {
            radius: height / 2
            color: parent.glyph === "muted-person" ? sheet.moderation : sheet.blue
            opacity: parent.visualFocus ? 0.26 : parent.checked ? 0.17 : parent.hovered ? 0.09 : 0
        }
    }

    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: sheet.tabs
                ActionIcon {
                    required property int index
                    required property var modelData
                    glyph: modelData.icon
                    label: modelData.label
                    checked: index === sheet.index
                    Accessible.selected: checked
                    onClicked: sheet.select(index)
                }
            }
            Item { Layout.fillWidth: true }
            ActionIcon {
                visible: !!sheet.locked
                glyph: "unlock"
                label: qsTr("Unlock private entries with your signer")
                onClicked: {
                    const event = sheet.locked
                    sheet.close()
                    sheet.unlock(event)
                }
            }
            ActionIcon { glyph: "close"; label: qsTr("Close"); onClicked: sheet.close() }
        }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: field
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                maximumLength: 256
                placeholderText: sheet.tab.label
                Accessible.name: qsTr("Search %1").arg(sheet.tab.label)
                selectByMouse: true
                Keys.onDownPressed: if (rows.count) { rows.currentIndex = 0; rows.forceActiveFocus() }
                onAccepted: {
                    if (sheet.canAdd && !rows.count) sheet.addEntry()
                    else if (rows.count) sheet.visit(sheet.filtered[0])
                }
            }
            Label { text: rows.count; color: sheet.muted }
            ActionIcon {
                visible: !sheet.accounts && !sheet.locked
                enabled: sheet.canAdd
                opacity: enabled ? 1 : 0.4
                glyph: "plus"
                label: sheet.hashtags ? qsTr("Follow hashtag") : qsTr("Mute word")
                onClicked: sheet.addEntry()
            }
        }
        ListView {
            id: rows
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: sheet.filtered.length
            onContentYChanged: if (sheet.visible) refresh.restart()
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            activeFocusOnTab: true
            Keys.onUpPressed: {
                if (currentIndex <= 0) field.forceActiveFocus()
                else decrementCurrentIndex()
            }
            Keys.onReturnPressed: sheet.visit(sheet.filtered[currentIndex])
            Keys.onEnterPressed: sheet.visit(sheet.filtered[currentIndex])
            Keys.onPressed: event => {
                if (sheet.muting && (event.key === Qt.Key_Delete || event.key === Qt.Key_Space)) {
                    event.accepted = true
                    if (!event.isAutoRepeat) currentItem?.unmute.begin(event.key)
                } else if (event.key === Qt.Key_Delete) {
                    event.accepted = true
                    const entry = sheet.filtered[currentIndex]
                    if (entry && !event.isAutoRepeat) sheet.change(entry.key, false, entry.label)
                }
            }
            Keys.onReleased: event => {
                if (sheet.muting && (event.key === Qt.Key_Delete || event.key === Qt.Key_Space)) {
                    event.accepted = true
                    if (!event.isAutoRepeat) currentItem?.unmute.release(event.key)
                }
            }
            delegate: RowLayout {
                id: row
                property alias unmute: hold
                readonly property var entry: sheet.filtered[index] || {key: "", label: "", detail: ""}
                required property int index
                width: rows.width - 8
                height: Math.max(52, title.implicitHeight + 10)
                spacing: 0
                ItemDelegate {
                    id: item
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.fillHeight: true
                    padding: 6
                    focusPolicy: Qt.NoFocus
                    Accessible.name: row.entry.label
                    highlighted: rows.activeFocus && rows.currentIndex === row.index
                    onClicked: {
                        rows.currentIndex = row.index
                        rows.forceActiveFocus()
                        sheet.visit(row.entry)
                    }
                    background: Rectangle {
                        radius: 12
                        color: sheet.blue
                        opacity: item.highlighted ? 0.16 : item.hovered ? 0.08 : 0
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        Rectangle {
                            visible: sheet.accounts
                            implicitWidth: 40
                            implicitHeight: 40
                            radius: 20
                            color: theme.light ? "#e5f4fe" : "#172d3a"
                            Text {
                                anchors.centerIn: parent
                                text: row.entry.label.slice(0, 1).toUpperCase()
                                color: sheet.blue
                                font.pixelSize: 17
                            }
                            Image {
                                anchors.fill: parent
                                source: row.entry.avatar ? backend.imageSource(row.entry.avatar) : ""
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
                                color: sheet.hashtags ? sheet.blue : sheet.ink
                                text: row.entry.label
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.weight: Font.Medium
                            }
                            Label {
                                visible: !!text
                                Layout.fillWidth: true
                                color: sheet.muted
                                text: row.entry.detail
                                textFormat: Text.PlainText
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
                HoldAction {
                    id: hold
                    visible: sheet.muting && !sheet.locked
                    enabled: sheet.visible && !rows.moving && !sheet.edits.pendingMutes.includes(row.entry.key)
                    selected: rows.activeFocus && rows.currentIndex === row.index
                    actionKey: row.entry.key
                    label: qsTr("Hold to unmute %1").arg(row.entry.label)
                    glyph: "muted-person"
                    tint: sheet.moderation
                    onConfirmed: sheet.change(row.entry.key, false, row.entry.label)
                }
                ActionIcon {
                    visible: !sheet.locked && !sheet.muting
                    enabled: sheet.tab.kind !== 3 || !sheet.edits.pendingFollows.includes(row.entry.key)
                    glyph: enabled ? "close" : "hourglass"
                    label: sheet.tab.kind === 10000 ? qsTr("Unmute") : qsTr("Unfollow")
                    description: sheet.tab.kind === 10000 ? qsTr("Unmute %1").arg(row.entry.label)
                                                           : qsTr("Unfollow %1").arg(row.entry.label)
                    onClicked: sheet.change(row.entry.key, false, row.entry.label)
                }
            }
        }
        ListStatus { Layout.fillWidth: true; edits: sheet.edits }
        Switch {
            text: qsTr("Show sensitive content")
            checked: sheet.sensitive
            onToggled: sheet.toggleSensitive(checked)
        }
    }
}
