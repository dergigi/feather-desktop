import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material

Item {
    id: self
    readonly property var bridge: typeof accountBridge === "undefined" ? null : accountBridge
    readonly property bool active: sheet.visible
    property string pubkey: ""
    property bool wallet: false
    property bool remembered: false
    Component.onCompleted: {
        if (bridge && bridge.hasSession) {
            mode = "login"
            sheet.open()
            send("resume")
        }
    }
    property string mode: ""
    property var row: ({})
    property string message: ""
    property string code: ""
    property bool busy: false
    property bool preparingQr: false
    readonly property bool writing: mode === "reply" || mode === "compose"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal viewProfile(string key)
    signal viewFollows(string key)
    signal published(var event)

    function send(action, value = "") {
        if (!bridge || busy) return
        busy = true
        preparingQr = action === "qr"
        if (writing) {
            editor.save()
            editor.progress = ({})
            editor.cancelling = false
        }
        message = ""
        bridge.send({action: action, remember: pubkey ? remembered : remember.checked, value: value, outbox: backend.profile.outbox || [],
            attachments: writing ? editor.attachments : [], picture: writing && editor.picture,
            choices: action === "vote" ? value : [],
            row: {id: row.id || "", root: row.root || "", address: row.address || "", rootAddress: row.rootAddress || "",
            poll: action === "vote" ? Object.assign({}, row.poll, {ballots: []}) : undefined,
            rootAuthor: row.rootAuthor || "", rootKind: row.rootKind || "",
            author: row.author || "", kind: row.kind || 1, lud16: row.lud16 || ""}})
    }
    function open(action, target = {}, selected = "") {
        if (busy) return
        mode = action
        row = target
        message = ""
        code = ""
        secret.clear()
        if (writing) editor.openDraft(pubkey, row.id || (backend.mode === "photos" ? "picture" : "compose"), selected)
        sheet.open()
        if (mode === "login" || mode === "wallet") secret.forceActiveFocus()
    }
    function showAccount() { open(pubkey ? "account" : "login") }
    function zap(target) { open(wallet ? "zap" : "wallet", target) }
    function reply(target, selected = "") { open("reply", target, selected) }
    function sendPoll(target, choices) {
        open("vote", target)
        send("vote", choices)
    }
    function compose() { open("compose") }
    function react(target) { open("react", target) }
    function submit() {
        if (busy) return
        if (writing && editor.canSend) send(mode, editor.text)
        else if (mode === "zap" || mode === "react") send(mode)
        else if ((mode === "login" || mode === "wallet") && secret.text.trim()) {
            send(mode, secret.text.trim())
            secret.clear()
        }
    }

    Connections {
        target: self.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            if (data.progress) {
                if (self.writing) editor.updateUpload(data.progress)
                return
            }
            self.preparingQr = false
            self.busy = false
            if (data.image) { self.code = data.image; return }
            self.code = ""
            if (data.error) {
                if (self.writing && data.pubkey !== undefined) editor.finish(false)
                if (data.pubkey !== undefined) { self.pubkey = data.pubkey; self.wallet = false; self.mode = "login" }
                self.message = data.error
                if (!sheet.visible) sheet.open()
                return
            }
            if (data.pubkey !== undefined) self.pubkey = data.pubkey
            if (data.remembered !== undefined) self.remembered = data.remembered
            if (data.wallet !== undefined) self.wallet = data.wallet
            if (self.writing && data.sent) editor.finish(true)
            if (data.temporary) {
                self.mode = "done"
                self.message = qsTr("Keyring unavailable. Connected for this session.")
                return
            }
            if (data.sent) {
                if (data.event) self.published(data.event)
                self.mode = "done"
                self.message = data.sent
                finish.restart()
            } else sheet.close()
        }
    }
    Timer { id: finish; interval: 1200; onTriggered: if (self.mode === "done") sheet.close() }

    Shortcut {
        sequence: "Ctrl+Return"
        enabled: sheet.visible && self.mode === "login" && !self.busy && !self.code
        onActivated: self.send("qr")
    }

    Popup {
        id: sheet
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(self.writing ? 640 : 456, parent ? parent.width - 24 : 456)
        height: Math.min(self.writing ? 490 : body.implicitHeight + 44, parent ? parent.height - 24 : 580)
        modal: true
        focus: true
        padding: 22
        closePolicy: self.busy ? (self.mode === "login" ? Popup.CloseOnEscape : Popup.NoAutoClose)
                               : Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: {
            if (self.mode === "login" && (self.code || self.busy) && self.bridge) {
                self.bridge.send({action: "cancel"})
                self.busy = false
                self.preparingQr = false
            }
            self.code = ""
            secret.clear()
            if (self.writing) editor.finish(false)
        }
        Material.accent: self.blue
        Material.foreground: self.ink
        background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
        contentItem: ColumnLayout {
            id: body
            spacing: 12
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 18
                color: self.ink
                elide: Text.ElideRight
                text: self.mode === "login" ? qsTr("Connect your signer")
                    : self.mode === "wallet" ? qsTr("Nostr Wallet Connect")
                    : self.mode === "account" ? qsTr("Account")
                    : self.mode === "compose" ? (editor.picture ? qsTr("New photo post") : qsTr("New note"))
                    : self.mode === "vote" ? qsTr("Vote")
                    : self.mode === "reply" ? qsTr("Reply to %1").arg(self.row.name || "")
                    : self.mode === "react" ? qsTr("Send 🧡 to %1?").arg(self.row.name || "")
                    : self.mode === "zap" ? qsTr("Zap %1?").arg(self.row.name || "") : ""
                visible: text.length > 0
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: self.mode === "zap" ? self.row.lud16 || qsTr("No Lightning address") : self.row.text || ""
                visible: text.length > 0 && (self.writing || self.mode === "zap" || self.mode === "react")
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: self.ink
                opacity: 0.75
            }
            Image {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredHeight: Math.min(320, sheet.parent ? sheet.parent.height - 145 : 320, body.width)
                Layout.preferredWidth: Layout.preferredHeight
                visible: self.code.length > 0
                source: self.code
                smooth: false
                cache: false
                Accessible.name: qsTr("Scan with your signer")
            }
            TextField {
                id: secret
                Layout.fillWidth: true
                visible: !self.code && !self.preparingQr && (self.mode === "login" || self.mode === "wallet")
                placeholderText: self.mode === "login" ? "bunker://" : "nostr+walletconnect://"
                echoMode: TextInput.Password
                enabled: !self.busy
                onAccepted: self.submit()
            }
            CheckBox {
                id: remember
                visible: self.mode === "login" && !self.code && !self.busy && !!self.bridge && self.bridge.canRemember
                checked: !!self.bridge && self.bridge.canRemember
                text: qsTr("Remember in desktop keyring")
            }
            Composer {
                id: editor
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: self.writing
                busy: self.busy
                ink: self.ink
                blue: self.blue
                onSubmit: self.submit()
                onWarning: message => self.message = message
                onCancelUpload: {
                    editor.cancelling = true
                    self.bridge.send({action: "cancelUpload"})
                }
            }
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: self.preparingQr
                running: visible
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: self.preparingQr ? qsTr("Finding available relays…")
                    : self.busy && !self.writing ? qsTr("Waiting for approval…") : self.message
                visible: text.length > 0
                wrapMode: Text.Wrap
                color: self.ink
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !self.writing && !self.busy && !self.code && self.mode !== "done" && self.mode !== "vote"
                Button {
                    visible: self.mode === "login" || self.mode === "account"
                    text: self.mode === "login" ? qsTr("Scan QR") : qsTr("Profile")
                    ToolTip.text: "Ctrl+Enter"
                    ToolTip.visible: hovered && self.mode === "login"
                    onClicked: {
                        if (self.mode === "login") self.send("qr")
                        else { sheet.close(); self.viewProfile(self.pubkey) }
                    }
                }
                Button {
                    visible: self.mode === "account"
                    text: self.wallet ? qsTr("Remove wallet") : qsTr("Wallet")
                    onClicked: self.wallet ? self.send("remove") : self.open("wallet")
                }
                Item { Layout.fillWidth: true }
                Button {
                    highlighted: self.mode !== "account"
                    enabled: self.mode === "login" || self.mode === "wallet" ? secret.text.trim().length > 0
                        : self.mode !== "zap" || !!self.row.lud16
                    text: self.mode === "login" || self.mode === "wallet" ? qsTr("Connect")
                        : self.mode === "account" ? qsTr("Log out")
                        : self.mode === "zap" ? qsTr("Zap 21 sats") : qsTr("Send")
                    onClicked: self.mode === "account" ? self.send("logout") : self.submit()
                }
            }
        }
    }
}
