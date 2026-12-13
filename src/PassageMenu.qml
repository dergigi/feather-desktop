pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Menu {
    id: actions
    required property color panel
    required property color blue
    property var editor: null
    property var row: null
    property string passage: ""
    property string link: ""
    property bool canReply: false
    property bool canTranslate: false
    signal reply(var note, string selection)
    signal mute(var note, string selection, var field)
    signal quote(var note)
    signal translate(var note, string selection)
    signal more(var note, string selection)
    signal copied()
    width: 306
    background: Rectangle { radius: 16; color: actions.panel }
    function show(note, field, url, replyAllowed, translationAllowed, centered = false) {
        row = note
        editor = field
        // Opening a menu can move focus away from the editor.
        passage = field.plainSelection
        link = url
        canReply = replyAllowed
        canTranslate = translationAllowed && !!passage
        if (centered) popup((parent.width - width) / 2, (parent.height - implicitHeight) / 2)
        else popup()
    }
    function clear() {
        editor = null
        row = null
        passage = ""
        link = ""
    }
    onClosed: Qt.callLater(() => { if (!actions.visible) actions.clear() })
    component Entry: MenuItem {
        enabled: visible
        height: visible ? implicitHeight : 0
        icon.color: actions.blue
    }
    Entry {
        visible: actions.canReply
        icon.source: "qrc:/icons/chat.svg"
        text: qsTr("Reply")
        onTriggered: actions.reply(actions.row, actions.passage)
    }
    Entry {
        visible: !!actions.link
        text: qsTr("Copy link")
        icon.source: "qrc:/icons/link.svg"
        onTriggered: { backend.copySelection(actions.link); actions.copied() }
    }
    Entry {
        visible: !!actions.passage
        text: qsTr("Copy")
        icon.source: "qrc:/icons/copy.svg"
        onTriggered: { backend.copySelection(actions.passage); actions.copied() }
    }
    Entry {
        text: qsTr("Select all")
        enabled: !!actions.editor
        onTriggered: {
            const field = actions.editor
            Qt.callLater(() => {
                if (field && field.visible) { field.forceActiveFocus(); field.selectAll() }
            })
        }
    }
    Entry {
        visible: actions.canTranslate
        text: qsTr("Translate offline")
        icon.source: "qrc:/icons/translate.svg"
        onTriggered: actions.translate(actions.row, actions.passage)
    }
    Entry {
        visible: !!backend.mutePhrase(actions.passage, actions.row?.muteBody || "", actions.row?.muteTitle || "")
        text: qsTr("Mute")
        icon.source: "qrc:/icons/muted-word.svg"
        onTriggered: actions.mute(actions.row, actions.passage, actions.editor)
    }
    Entry {
        visible: actions.canReply
        text: qsTr("Quote post")
        icon.source: "qrc:/icons/compose.svg"
        onTriggered: actions.quote(actions.row)
    }
    Entry {
        visible: !!actions.row?.original
        text: qsTr("More actions")
        onTriggered: actions.more(actions.row, actions.passage)
    }
}
