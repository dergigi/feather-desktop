pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

Popup {
    id: sheet
    signal profile(string key)
    signal thread(string id)
    property string noteId: ""
    property var details: ({})
    property int selected: 0
    readonly property var tabs: [
        ["replies", "chat", qsTr("Replies")],
        ["reposts", "repost", qsTr("Reposts")],
        ["reactions", "heart", qsTr("Reactions")],
        ["zaps", "bolt", qsTr("Zaps")]
    ]
    readonly property string tab: tabs[selected][0]
    readonly property var entries: details[tab] || []
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(524, parent ? parent.width - 24 : 524)
    readonly property int longest: Math.max(0, ...tabs.map(t => details[t[0]]?.length || 0))
    height: Math.min(564, 108 + Math.max(2, longest) * 84, parent ? parent.height - 24 : 564)
    modal: true
    focus: true
    padding: 18
    Material.foreground: ink
    Material.accent: blue
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }

    function show(note, tab) {
        if (!note?.id) return
        noteId = note.id
        details = note.details || {}
        const wanted = tabs.findIndex(t => t[0] === tab)
        select(wanted >= 0 ? wanted : Math.max(0, tabs.findIndex(t => details[t[0]]?.length)))
        open()
    }
    function select(index) {
        selected = Math.max(0, Math.min(tabs.length - 1, index))
        rows.currentIndex = entries.length ? 0 : -1
        rows.positionViewAtBeginning()
        rows.forceActiveFocus()
    }
    function refresh(note) {
        if (!visible || !noteId || note?.id !== noteId || !note.details) return
        // Model the length, so metadata updates leave the delegates in place.
        // On inserts, follow the selected event and anchor the visible rows.
        const current = entries[rows.currentIndex]?.id
        const first = rows.indexAt(1, rows.contentY + 1)
        const anchor = first > 0 ? entries[first]?.id : ""
        const offset = first > 0 ? rows.contentY - (rows.itemAtIndex(first)?.y || 0) : 0
        details = note.details
        const next = current ? entries.findIndex(entry => entry.id === current) : -1
        rows.currentIndex = !entries.length ? -1 : next >= 0 ? next : Math.max(0, Math.min(rows.currentIndex, entries.length - 1))
        if (anchor) {
            const index = entries.findIndex(entry => entry.id === anchor)
            if (index >= 0 && index !== first) {
                rows.positionViewAtIndex(index, ListView.Beginning)
                rows.contentY += offset
                rows.returnToBounds()
            }
        }
    }
    function visit(entry, actorOnly = false) {
        if (!entry) return
        const reply = !actorOnly && tab === "replies" && !!entry.id
        const key = reply ? entry.id : entry.author
        if (!key) return
        close()
        if (reply) thread(key)
        else profile(key)
    }
    function stamp(seconds) {
        if (!seconds) return ""
        const age = Date.now() / 1000 - seconds
        if (age < 60) return qsTr("now")
        if (age < 3600) return qsTr("%1m").arg(Math.floor(age / 60))
        if (age < 86400) return qsTr("%1h").arg(Math.floor(age / 3600))
        return new Date(seconds * 1000).toLocaleDateString(Qt.locale(), "d MMM")
    }
    onOpened: rows.forceActiveFocus()
    onClosed: { noteId = ""; details = ({}) }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: sheet.tabs
                ToolButton {
                    id: category
                    required property int index
                    required property var modelData
                    readonly property bool chosen: sheet.selected === index
                    Layout.fillWidth: true
                    Layout.minimumWidth: 48
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 48
                    focusPolicy: Qt.NoFocus
                    padding: 4
                    spacing: 5
                    icon.source: "qrc:/icons/" + modelData[1] + ".svg"
                    icon.width: chosen ? 23 : 20
                    icon.height: icon.width
                    icon.color: chosen || hovered ? sheet.blue : sheet.muted
                    Material.foreground: icon.color
                    text: String(sheet.details[modelData[0]]?.length || 0)
                    Accessible.name: modelData[2] + " " + text
                    Accessible.selected: chosen
                    ToolTip.visible: hovered
                    ToolTip.text: modelData[2] + "  " + (index + 1)
                    ToolTip.delay: 350
                    background: Rectangle {
                        radius: height / 2
                        color: sheet.blue
                        opacity: category.chosen ? 0.17 : category.hovered ? 0.08 : 0
                    }
                    onClicked: sheet.select(index)
                }
            }
            ToolButton {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                focusPolicy: Qt.NoFocus
                icon.source: "qrc:/icons/close.svg"
                icon.color: sheet.muted
                Accessible.name: qsTr("Close")
                onClicked: sheet.close()
            }
        }
        ListView {
            id: rows
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: sheet.entries.length
            clip: true
            focus: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: event => {
                const key = event.key
                if (key >= Qt.Key_1 && key <= Qt.Key_4) sheet.select(key - Qt.Key_1)
                else if (key === Qt.Key_Left || key === Qt.Key_BracketLeft) sheet.select(sheet.selected - 1)
                else if (key === Qt.Key_Right || key === Qt.Key_BracketRight) sheet.select(sheet.selected + 1)
                else if (key === Qt.Key_Tab || key === Qt.Key_Backtab) {
                    const reverse = key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier)
                    sheet.select((sheet.selected + (reverse ? 3 : 1)) % 4)
                } else if (key === Qt.Key_J || key === Qt.Key_Down) rows.incrementCurrentIndex()
                else if (key === Qt.Key_K || key === Qt.Key_Up) rows.decrementCurrentIndex()
                else if (key === Qt.Key_Home) rows.currentIndex = 0
                else if (key === Qt.Key_End) rows.currentIndex = rows.count - 1
                else if (key === Qt.Key_P || key === Qt.Key_Enter || key === Qt.Key_Return)
                    sheet.visit(sheet.entries[rows.currentIndex], key === Qt.Key_P)
                else return
                event.accepted = true
            }
            ControlsImpl.IconImage {
                visible: !rows.count
                x: (rows.width - width) / 2
                y: (rows.height - height) / 2
                source: "qrc:/icons/people.svg"
                sourceSize: Qt.size(28, 28)
                color: sheet.muted
                opacity: 0.55
                Accessible.name: qsTr("No note details")
            }
            delegate: ItemDelegate {
                id: row
                required property int index
                readonly property var entry: sheet.entries[index] || ({})
                readonly property string name: entry.author ? entry.name || entry.author.slice(0, 10) + "…" : qsTr("Anonymous")
                readonly property bool reply: sheet.tab === "replies"
                readonly property bool zap: sheet.tab === "zaps"
                width: rows.width - 8
                height: Math.max(56, info.implicitHeight + 20)
                highlighted: rows.currentIndex === index
                focusPolicy: Qt.NoFocus
                padding: 6
                Accessible.name: [name, detail.text, preview.text, time.text].filter(Boolean).join(", ")
                Accessible.selected: highlighted
                onClicked: {
                    rows.currentIndex = index
                    sheet.visit(entry)
                }
                background: Rectangle {
                    radius: 12
                    color: sheet.blue
                    opacity: row.highlighted ? 0.16 : row.hovered ? 0.08 : 0
                }
                contentItem: RowLayout {
                    spacing: 10
                    ToolButton {
                        visible: !!row.entry.author
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        padding: 5
                        focusPolicy: Qt.NoFocus
                        Accessible.name: qsTr("Open %1’s profile").arg(row.name)
                        contentItem: Avatar { person: row.entry.author ? row.entry : ({}) }
                        onClicked: sheet.visit(row.entry, true)
                    }
                    ControlsImpl.IconImage {
                        visible: !row.entry.author
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 32
                        fillMode: Image.PreserveAspectFit
                        source: "qrc:/icons/person.svg"
                        color: sheet.muted
                    }
                    ColumnLayout {
                        id: info
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 3
                        Label {
                            Layout.fillWidth: true
                            text: row.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.weight: Font.Medium
                        }
                        Label {
                            id: preview
                            visible: !!text
                            Layout.fillWidth: true
                            text: row.reply || row.zap ? row.entry.text || "" : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                            color: sheet.muted
                            font.pixelSize: 13
                        }
                    }
                    Image {
                        id: custom
                        source: sheet.tab === "reactions" && row.entry.image ? backend.imageSource(row.entry.image) : ""
                        visible: status === Image.Ready && implicitWidth > 1
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        sourceSize: Qt.size(84, 84)
                    }
                    Label {
                        id: detail
                        visible: !!text && !custom.visible
                        Layout.maximumWidth: rows.width * 0.35
                        text: row.zap && row.entry.amount ? qsTr("%1 sats").arg(row.entry.amount)
                            : sheet.tab !== "reactions" ? ""
                            : !row.entry.text || row.entry.text === "+" ? "🧡" : row.entry.text
                        textFormat: Text.PlainText
                        font.pixelSize: row.zap || row.entry.image ? 13 : 20
                        font.weight: Font.Medium
                        color: row.zap ? (theme.light ? "#966200" : "#ffb300") : sheet.blue
                        elide: Text.ElideRight
                    }
                    Label {
                        id: time
                        text: sheet.stamp(row.entry.created)
                        color: sheet.muted
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
