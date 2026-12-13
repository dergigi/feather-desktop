pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material

Popup {
    id: sheet
    required property color ink
    required property color blue
    required property color panel
    property string output: ""
    property string reason: ""
    property string detected: ""
    property bool passage: false
    readonly property bool setup: reason === "setup" || reason === "unavailable"
    readonly property string target: translator.language.split("-")[0]
    readonly property bool running: passage && !!translations.pending
    signal notice(string message)

    function eligible(row) {
        return !!row?.original?.content?.trim() && row.id === row.original.id && !row.gap
            && !row.notification && [1, 1111, 30023, 1621].includes(row.kind)
    }
    function request(row, selection = "") {
        if (!eligible(row)) return
        if (translations.pending) {
            if (translations.pending === row.id) translations.cancel()
            else notice(qsTr("Another translation is in progress."))
            return
        }
        passage = !!selection.trim()
        if (passage) open()
        translations.translate(row.id, passage ? selection : row.original.content, passage)
    }
    Connections {
        target: translations
        function onPassage(text) { sheet.output = text }
        function onFailure(reason, language) {
            sheet.reason = reason
            sheet.detected = language
            sheet.open()
        }
    }
    Connections {
        target: translator
        function onChanged() { sheet.close() }
    }
    onClosed: {
        if (passage) translations.cancel()
        passage = false
        output = ""
        reason = ""
        detected = ""
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(496, parent.width - 30)
    height: Math.min(parent.height - 32, body.implicitHeight + padding * 2)
    modal: true
    focus: true
    padding: 22
    Material.accent: blue
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: sheet.panel }
    contentItem: ColumnLayout {
        id: body
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                color: sheet.ink
                text: sheet.setup ? qsTr("Set up offline translation") : qsTr("Translate offline")
                wrapMode: Text.Wrap
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            BusyIndicator {
                implicitWidth: 28
                implicitHeight: 28
                visible: sheet.running
                running: visible
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.min(340, result.implicitHeight)
            contentWidth: availableWidth
            clip: true
            TextArea {
                id: result
                padding: 0
                color: sheet.ink
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                background: null
                font.pixelSize: 16
                text: sheet.output || (sheet.running ? qsTr("Translating the selected text…")
                    : sheet.reason === "shorter" ? qsTr("Select a shorter passage. Feather can translate up to 20,000 characters at once.")
                    : sheet.reason === "setup" ? qsTr("Download the local translator first. Once it’s installed, Feather can identify the language and tell you which model you need.")
                    : sheet.reason === "unavailable" && sheet.detected ? qsTr("Feather detected %1. Download a model to translate it into your desktop language.").arg(sheet.detected)
                    : qsTr("Couldn’t translate this text offline. Try a longer passage or check your installed language models."))
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: sheet.running ? qsTr("Cancel") : qsTr("Close")
                onClicked: sheet.close()
            }
        }
    }
}
