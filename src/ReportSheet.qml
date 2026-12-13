pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Controls.Material
import QtQuick.Layouts
import "NoticeContext.js" as NoticeContext

Popup {
    id: sheet
    required property string owner
    required property var bridge
    signal requestMute(var person)
    signal failed(string message, string diagnostic)

    parent: Overlay.overlay
    width: Math.min(524, parent ? parent.width - 16 : 524)
    height: Math.min(body.implicitHeight + 40, parent ? parent.height - 16 : 480)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? parent.height - height - 8 : 0
    padding: 20
    modal: true
    focus: true
    closePolicy: busy ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
    Material.foreground: ink
    Material.accent: red
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color red: theme.light ? "#a83838" : "#f1a4a4"
    readonly property color container: theme.light ? "#ffdad6" : "#653438"
    readonly property var reasons: [
        {glyph: "spam", label: qsTr("Spam / scam"), tag: "spam"},
        {glyph: "report-robot", label: qsTr("AI slop"), tag: "other", prefix: "AI slop"},
        {glyph: "report-mask", label: qsTr("Impersonation"), tag: "impersonation"},
        {glyph: "sensitive-content", label: qsTr("Nudity / sexual content"), tag: "nudity"},
        {glyph: "muted-word", label: qsTr("Abuse / hateful speech"), tag: "profanity"},
        {glyph: "bug-report", label: qsTr("Malware"), tag: "malware"},
        {glyph: "report-gavel", label: qsTr("Illegal content"), tag: "illegal"},
        {glyph: "report-flag", label: qsTr("Other"), tag: "other"}
    ]
    property var person: ({})
    property bool details: false
    property string stage: ""
    property string eventId: ""
    readonly property bool busy: stage !== ""
    readonly property bool secret: /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(explanation.text)
    readonly property bool ready: visible && !!owner && !!person.author && owner !== person.author
        && reason.currentIndex >= 0 && !busy && !secret && explanation.length <= 1000 && !reason.popup.visible
    readonly property var choice: reasons[reason.currentIndex]
    readonly property string content: {
        const value = explanation.text.replace(/\s+$/, "")
        return choice?.prefix ? choice.prefix + (value ? "\n\n" + value : "") : value
    }

    function reset() {
        stage = ""
        eventId = ""
        person = ({})
        reason.currentIndex = 0
        explanation.clear()
        details = false
        mute.checked = true
    }
    function show(target) {
        if (busy || !owner || !target?.author || owner === target.author || !/^[a-f0-9]{64}$/.test(target.author)) return
        if (target.author !== person.author) reset()
        person = {author: target.author, name: target.name || "", avatar: target.avatar || ""}
        open()
    }
    function submit() {
        if (!ready || !bridge || bridge.preview) return
        eventId = ""
        stage = "checking"
        backend.sendReport(person.author, choice.tag, content, {})
    }
    function failure(message) {
        const name = NoticeContext.profileName(person.author, person.name === person.author ? "" : person.name)
        const text = qsTr("Report %1").arg(name) + ": " + (message || qsTr("Couldn’t confirm the report. Send again to retry."))
        failed(text, [text, stage, owner, person.author, eventId].filter(Boolean).join("\n"))
        stage = ""
    }
    function shortKey(key) {
        return key ? key.slice(0, 8) + "…" + key.slice(-6) : ""
    }
    onOwnerChanged: {
        if (!person.author) return
        close()
        reset()
    }
    onOpened: reason.forceActiveFocus()
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: sheet.ready
        onActivated: sheet.submit()
    }
    Connections {
        target: backend
        function onReportResult(target, status, id, diagnostic) {
            if (!sheet.busy || target !== sheet.person.author) return
            sheet.eventId = id
            if (status === "sign" && sheet.stage === "checking") {
                sheet.stage = "signing"
                sheet.bridge.send({action: "signReport", owner: sheet.owner, target: target,
                    reason: sheet.choice.tag, content: sheet.content})
            } else if (status === "sent") {
                const person = sheet.person
                const alsoMute = mute.checked && !backend.profile.muted?.includes(person.author)
                sheet.close()
                sheet.reset()
                if (alsoMute) sheet.requestMute(person)
            } else {
                sheet.failure(diagnostic)
            }
        }
    }
    Connections {
        target: sheet.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            const report = data.report
            if (!report || sheet.stage !== "signing" || report.owner !== sheet.owner || report.target !== sheet.person.author) return
            if (!report.event) { sheet.failure(report.error); return }
            sheet.stage = "sending"
            backend.sendReport(report.target, sheet.choice.tag, sheet.content, report.event)
        }
    }

    contentItem: ScrollView {
        id: viewport
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            id: body
            width: viewport.availableWidth
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                ToolButton {
                    enabled: !sheet.busy
                    icon.source: "qrc:/icons/close.svg"
                    Accessible.name: qsTr("Close report")
                    onClicked: sheet.close()
                }
                Label {
                    text: qsTr("Report account")
                    font.pixelSize: 17
                    font.weight: Font.Medium
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Label {
                    Layout.maximumWidth: body.width * 0.4
                    text: qsTr("As %1").arg(backend.profile.self?.name || sheet.shortKey(sheet.owner))
                    textFormat: Text.PlainText
                    color: sheet.muted
                    elide: Text.ElideRight
                }
                Avatar { person: backend.profile.self || ({}); Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: width < 360 ? 1 : 2
                columnSpacing: 12
                RowLayout {
                    Layout.fillWidth: true
                    Avatar { person: sheet.person; Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.weight: Font.Medium
                            text: sheet.person.name || sheet.shortKey(sheet.person.author)
                        }
                        Label {
                            Layout.fillWidth: true
                            color: sheet.muted
                            font.pixelSize: 12
                            text: sheet.shortKey(sheet.person.author)
                            visible: !!sheet.person.name
                            elide: Text.ElideMiddle
                        }
                    }
                }
                ComboBox {
                    id: reason
                    leftPadding: 12
                    popup.background: Rectangle { radius: 12; color: theme.light ? "#edf4f9" : "#23313c" }
                    Layout.fillWidth: true
                    Layout.preferredWidth: 216
                    Layout.minimumWidth: Math.min(body.width, 196)
                    enabled: !sheet.busy
                    model: sheet.reasons
                    textRole: "label"
                    currentIndex: 0
                    Accessible.name: qsTr("Reason")
                    Material.foreground: sheet.red
                    delegate: ItemDelegate {
                        required property int index
                        required property var modelData
                        width: reason.width
                        highlighted: reason.highlightedIndex === index
                        text: modelData.label
                        icon.source: "qrc:/icons/" + modelData.glyph + ".svg"
                        icon.width: 20
                        icon.height: 20
                        icon.color: sheet.red
                        font.capitalization: Font.MixedCase
                    }
                    contentItem: RowLayout {
                        spacing: 6
                        ControlsImpl.IconImage {
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20
                            source: sheet.choice ? "qrc:/icons/" + sheet.choice.glyph + ".svg" : ""
                            color: sheet.red
                        }
                        Label {
                            Layout.fillWidth: true
                            color: sheet.red
                            text: reason.displayText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            font.weight: Font.Medium
                            font.pixelSize: 14
                        }
                    }
                    background: Rectangle {
                        radius: height / 2
                        color: sheet.container
                        border.color: reason.visualFocus ? sheet.red : "transparent"
                        implicitHeight: 46
                    }
                }
            }
            Button {
                visible: !sheet.details
                enabled: !sheet.busy
                flat: true
                font.capitalization: Font.MixedCase
                icon.source: "qrc:/icons/plus.svg"
                text: qsTr("Details (optional)")
                onClicked: { sheet.details = true; explanation.forceActiveFocus() }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 108
                visible: sheet.details
                TextArea {
                    id: explanation
                    enabled: !sheet.busy
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    selectByMouse: true
                    placeholderText: qsTr("Details (optional)")
                    Accessible.name: placeholderText
                    KeyNavigation.tab: mute.visible ? mute : send
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Reports are public.")
                    wrapMode: Text.Wrap
                    color: sheet.red
                }
                Label {
                    visible: sheet.details
                    color: explanation.length > 1000 ? sheet.red : sheet.muted
                    text: explanation.length + " / 1000"
                }
            }
            Label {
                Layout.fillWidth: true
                visible: sheet.secret
                color: sheet.red
                text: qsTr("Remove private keys and connection links before sending.")
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                CheckBox {
                    id: mute
                    visible: !sheet.busy && !backend.profile.muted?.includes(sheet.person.author)
                    text: qsTr("Mute after reporting")
                }
                Label {
                    Layout.fillWidth: true
                    visible: sheet.busy
                    wrapMode: Text.Wrap
                    text: sheet.stage === "signing" ? qsTr("Waiting for your signer…") : qsTr("Sending report…")
                }
                Item { Layout.fillWidth: true }
                RoundButton {
                    id: send
                    enabled: sheet.ready
                    implicitWidth: 48
                    implicitHeight: 48
                    icon.source: "qrc:/icons/send.svg"
                    icon.color: sheet.red
                    Material.background: sheet.container
                    Accessible.name: qsTr("Send public report")
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: qsTr("Send public report") + "  Ctrl+Enter"
                    onClicked: sheet.submit()
                }
            }
        }
    }
}
