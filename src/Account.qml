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
    property var drafts: ({})
    readonly property bool writing: mode === "reply" || mode === "compose"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal viewProfile(string key)
    signal viewFollows(string key)

    function send(action, value = "") {
        if (!bridge || busy) return
        busy = true
        message = ""
        bridge.send({action: action, remember: pubkey ? remembered : remember.checked, value: value, outbox: backend.profile.outbox || [], row: {id: row.id || "", root: row.root || "",
            rootAuthor: row.rootAuthor || "", rootKind: row.rootKind || "",
            author: row.author || "", kind: row.kind || 1, lud16: row.lud16 || ""}})
    }
    function open(action, target = {}) {
        if (busy) return
        mode = action
        row = target
        message = ""
        code = ""
        secret.clear()
        if (writing) {
            editor.text = drafts[row.id || "compose"] || ""
            editor.cursorPosition = editor.length
        }
        sheet.open()
        if (writing) editor.forceActiveFocus()
        else if (mode === "login" || mode === "wallet") secret.forceActiveFocus()
    }
    function showAccount() { open(pubkey ? "account" : "login") }
    function zap(target) { open(wallet ? "zap" : "wallet", target) }
    function reply(target) { open("reply", target) }
    function compose() { open("compose") }
    function react(target) { open("react", target) }
    function submit() {
        if (busy) return
        if (writing && editor.text.trim()) send(mode, editor.text)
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
            self.busy = false
            if (data.image) { self.code = data.image; return }
            self.code = ""
            if (data.error) {
                if (data.pubkey !== undefined) { self.pubkey = data.pubkey; self.wallet = false; self.mode = "login" }
                self.message = data.error
                if (!sheet.visible) sheet.open()
                return
            }
            if (data.pubkey !== undefined) self.pubkey = data.pubkey
            if (data.remembered !== undefined) self.remembered = data.remembered
            if (data.wallet !== undefined) self.wallet = data.wallet
            if (!self.pubkey) self.drafts = ({})
            if (self.writing) { delete self.drafts[self.row.id || "compose"]; editor.clear() }
            if (data.temporary) {
                self.mode = "done"
                self.message = qsTr("Keyring unavailable. Connected for this session.")
                return
            }
            if (data.sent) {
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
        width: Math.min(456, parent ? parent.width - 24 : 456)
        height: Math.min(body.implicitHeight + 44, parent ? parent.height - 24 : 580)
        modal: true
        focus: true
        padding: 22
        closePolicy: self.busy ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: {
            if (self.code && self.bridge) self.bridge.send({action: "cancel"})
            self.code = ""
            secret.clear()
            if (self.writing) self.drafts[self.row.id || "compose"] = editor.text
            editor.clear()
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
                    : self.mode === "compose" ? qsTr("New note")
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
                visible: !self.code && (self.mode === "login" || self.mode === "wallet")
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
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 160
                Layout.minimumHeight: 50
                visible: self.writing
                TextArea {
                    id: editor
                    readOnly: self.busy
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    placeholderText: qsTr("Write a note")
                    Keys.onReturnPressed: event => {
                        if (event.modifiers & Qt.ControlModifier) self.submit()
                        else event.accepted = false
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: self.busy ? qsTr("Waiting for approval…") : self.message
                visible: text.length > 0
                wrapMode: Text.Wrap
                color: self.ink
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !self.busy && !self.code && self.mode !== "done"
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
                    enabled: self.writing ? editor.text.trim().length > 0
                        : self.mode === "login" || self.mode === "wallet" ? secret.text.trim().length > 0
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
