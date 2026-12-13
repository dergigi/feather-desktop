pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

Popup {
    id: sheet
    required property string owner
    required property bool signerBusy
    signal notice(string message, bool warning)
    property string repository: ""
    property var relays: []
    property string kind: "bug"
    property string error: ""
    property string stage: ""
    property string published: ""
    property bool loading: false
    property bool dirty: false
    readonly property bool busy: stage !== ""
    readonly property var person: backend.profile.self || ({})
    readonly property string accountName: person.name || owner.slice(0, 12) + "…"
    readonly property string destination: repository ? repository.split(":").slice(2).join(":") : "feather"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color red: theme.light ? "#a83838" : "#f1a4a4"
    readonly property bool secret: /(?:nsec|ncryptsec|nbunksec)1[0-9a-z]{20,}|(?:bunker|nostr\+?walletconnect|nostrconnect):\/\//i.test(subject.text + "\n" + details.text)
    readonly property bool composing: subject.inputMethodComposing || details.inputMethodComposing
    readonly property bool tooLong: details.length > 40000
    readonly property bool ready: visible && !!owner && backend.loggedIn && !loading && !busy && !signerBusy && !published
        && !secret && !tooLong && !!subject.text.trim() && !!details.text.trim()

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(640, parent ? parent.width - 24 : 640)
    height: Math.min(550, parent ? parent.height - 24 : 550)
    padding: 18
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    Material.foreground: ink
    Material.accent: blue
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }

    // Only crash diagnostics receive redaction. Always show the result for review.
    function redact(raw) {
        return raw.slice(0, 64000)
            .replace(/(?:https?|wss?|nostr\+?walletconnect|bunker|nostrconnect):\/\/[^\s<>]+/gi, "[URL removed]")
            .replace(/(?:nsec|ncryptsec|nbunksec)1[0-9a-z]+/gi, "[secret removed]")
            .replace(/(authorization|secret|password|token|preimage|private[_ -]?key)\s*[:=]\s*[^\n]+/gi, "$1=[removed]")
            .replace(/\b[0-9a-f]{64}\b/gi, "[identifier removed]")
            .replace(/\/(?:home|Users|root|tmp|run\/user|mnt|media)\/[^\s]+/g, "[local path removed]")
            .replace(/\x60{3}/g, "'''").slice(0, 38000)
    }
    function show(feature, repo = "", prefill = "", hints = []) {
        if (visible || !owner || !backend.loggedIn) return
        if (busy) { open(); return }
        loading = true
        repository = repo
        relays = hints
        kind = prefill ? "crash" : feature ? "feature" : "bug"
        stage = ""
        published = ""
        const draft = issuePublisher.load(repository, kind)
        error = draft.error || ""
        dirty = false
        subject.text = draft.title || ""
        details.text = draft.body || ""
        if (prefill && !subject.text && !details.text && !error) {
            const text = redact(prefill)
            const reason = text.split("\n").find(line => /exception|error:|signal /i.test(line))
            subject.text = reason ? qsTr("Crash in Feather · %1").arg(reason.slice(0, 125)) : qsTr("Feather crashed")
            details.text = "\x60\x60\x60text\n" + text + "\n\x60\x60\x60"
            dirty = true
            saveLater.restart()
        }
        loading = false
        open()
    }
    function edited() {
        if (loading || !visible || busy || published) return
        dirty = true
        error = ""
        saveLater.restart()
    }
    function flush() {
        saveLater.stop()
        if (!dirty || loading || busy || published || secret || tooLong) return
        if (issuePublisher.save(repository, kind, subject.text, details.text)) dirty = false
        else error = qsTr("Couldn’t save the draft. Copy your text before closing.")
    }
    function submit() {
        if (!ready || accountBridge.preview) return
        saveLater.stop()
        stage = "checking"
        error = ""
        issuePublisher.send(repository, kind, subject.text, details.text, relays)
    }
    Timer { id: saveLater; interval: 300; onTriggered: sheet.flush() }
    onOpened: {
        if (subject.text) details.forceActiveFocus()
        else subject.forceActiveFocus()
    }
    onAboutToHide: flush()
    onClosed: if (!busy) clearForm()
    function clearForm() {
        saveLater.stop()
        stage = ""
        subject.clear()
        details.clear()
        relays = []
        error = ""
        published = ""
        dirty = false
    }
    Connections {
        target: issuePublisher
        function onSessionEnding() {
            if (sheet.visible) sheet.close()
            sheet.clearForm()
        }
        function onProgress(stage) {
            if (!sheet.busy) return
            // The publisher persists the exact draft before asking for a signature.
            sheet.dirty = false
            sheet.stage = stage
        }
        function onFailed(message) {
            if (!sheet.busy) return
            sheet.stage = ""
            if (sheet.visible) sheet.error = message
            else {
                sheet.clearForm()
                sheet.notice(message, true)
            }
        }
        function onSent(url) {
            if (!sheet.busy) return
            sheet.stage = ""
            sheet.dirty = false
            sheet.published = url
            if (sheet.kind === "crash") crashNotice.dismiss()
            if (sheet.visible) viewIssue.forceActiveFocus()
            else {
                sheet.clearForm()
                sheet.notice(qsTr("Issue published"), false)
            }
        }
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: sheet.ready
        onActivated: sheet.submit()
    }
    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            ToolButton {
                icon.source: "qrc:/icons/close.svg"
                Accessible.name: sheet.busy ? qsTr("Hide while sending") : qsTr("Close issue draft")
                ToolTip.visible: sheet.busy && (hovered || visualFocus)
                ToolTip.text: Accessible.name
                onClicked: sheet.close()
            }
            Item { Layout.fillWidth: true }
            Avatar { person: sheet.person; Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
        }
        ColumnLayout {
            visible: !sheet.published
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: sheet.kind === "feature" ? qsTr("Suggest a feature") : qsTr("Report a bug")
                font.pixelSize: 22
                elide: Text.ElideRight
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ControlsImpl.IconImage {
                    source: sheet.kind === "feature" ? "qrc:/icons/feature-request.svg" : "qrc:/icons/bug-report.svg"
                    color: sheet.blue
                    sourceSize: Qt.size(20, 20)
                }
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: sheet.destination
                    textFormat: Text.PlainText
                    color: sheet.muted
                    elide: Text.ElideMiddle
                    Accessible.name: qsTr("Repository · %1").arg(sheet.destination)
                }
                Label {
                    visible: !!sheet.repository
                    text: sheet.repository.split(":")[1]?.slice(0, 10) + "…"
                    color: sheet.muted
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                }
            }
            TextField {
                id: subject
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                placeholderText: qsTr("Title")
                Accessible.name: placeholderText
                maximumLength: 160
                selectByMouse: true
                readOnly: sheet.busy
                onTextEdited: sheet.edited()
                onAccepted: details.forceActiveFocus()
                KeyNavigation.tab: details
            }
            ScrollView {
                id: editor
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 72
                clip: true
                TextArea {
                    id: details
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    readOnly: sheet.busy
                    selectByMouse: true
                    Accessible.name: sheet.kind === "feature" ? qsTr("Your idea") : qsTr("What happened?")
                    Label {
                        x: details.leftPadding
                        y: details.topPadding
                        visible: !details.length && !details.inputMethodComposing
                        text: details.Accessible.name
                        color: sheet.muted
                    }
                    onTextChanged: sheet.edited()
                    KeyNavigation.tab: submitButton
                    topPadding: 16
                    bottomPadding: 16
                    leftPadding: 16
                    rightPadding: 16
                    background: Rectangle {
                        radius: 18
                        color: theme.light ? "#e6f1f8" : "#10171c"
                        border.color: details.activeFocus ? sheet.blue : "transparent"
                    }
                }
            }
            RowLayout {
                visible: sheet.secret || sheet.tooLong || !!sheet.error
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    color: sheet.red
                    text: sheet.secret ? qsTr("Remove private keys and connection links to save this draft.")
                        : sheet.tooLong ? qsTr("Shorten the details to 40,000 characters to save this draft.") : sheet.error
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                ToolButton {
                    visible: !!sheet.error
                    icon.source: "qrc:/icons/copy.svg"
                    Accessible.name: qsTr("Copy issue diagnostics")
                    onClicked: backend.copySelection(sheet.error)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumHeight: 48
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: qsTr("Public issue · %1").arg(sheet.accountName)
                    textFormat: Text.PlainText
                    color: sheet.muted
                    elide: Text.ElideRight
                }
                ReportSendButton {
                    enabled: sheet.ready
                    stage: sheet.stage
                    id: submitButton
                    implicitWidth: 56
                    spinnerSize: 24
                    icon.color: !enabled ? sheet.muted : theme.light ? "#ffffff" : "#10171c"
                    fill: enabled ? sheet.blue : theme.light ? "#e6f1f8" : "#263844"
                    focusColor: sheet.ink
                    label: qsTr("Publish public issue")
                    progressLabel: qsTr("Publishing issue…")
                    onClicked: sheet.submit()
                }
            }
        }
        Item {
            visible: !!sheet.published
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                anchors.centerIn: parent
                ControlsImpl.IconImage {
                    Layout.alignment: Qt.AlignHCenter
                    source: "qrc:/icons/check.svg"
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Issue published")
                    sourceSize: Qt.size(40, 40)
                    color: sheet.blue
                }
                Button {
                    id: viewIssue
                    flat: true
                    text: qsTr("View issue")
                    Material.foreground: sheet.blue
                    onClicked: if (!Qt.openUrlExternally(sheet.published)) sheet.error = qsTr("Couldn’t open the issue.")
                }
                Label { visible: !!sheet.error; color: sheet.red; text: sheet.error; textFormat: Text.PlainText }
            }
        }
    }
}
