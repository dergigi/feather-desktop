import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: self
    required property color ink
    required property color blue
    required property bool busy
    property string account: ""
    property string target: ""
    property string quote: ""
    property bool ready: false
    property var attachments: []
    property var progress: ({})
    property bool cancelling: false
    readonly property bool picture: target === "picture"
    readonly property bool editable: ready && !busy
    property var draft: ({})
    readonly property string text: draft.text || ""
    readonly property bool sensitive: /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(text)
    readonly property bool canSend: editable && text.length <= 8000 && !sensitive
        && (attachments.length > 0 || (!picture && text.trim().length > 0))
    readonly property bool uploading: busy && (progress.stage === "mining" || (attachments.length > 0 && progress.stage !== "signing"))
    signal submit()
    signal cancelUpload()
    signal warning(string message)

    function openDraft(key, id, selected) {
        ready = false
        account = key
        target = id
        quote = selected.trim()
        progress = ({})
        cancelling = false
        attachmentPicker.load(key, id)
    }
    function save() {
        delay.stop()
        if (!ready || sensitive) return
        attachmentPicker.save(account, target, text || attachments.length ? {text, attachments, mentions: draft.mentions || []} : {})
    }
    function finish(sent) {
        attachmentPicker.cancel()
        if (sent) attachmentPicker.save(account, target, {})
        else save()
        ready = false
        target = ""
        mentions.editedAt = -1
        field.clear()
        draft = ({})
        attachments = []
        preview.close()
    }
    function add(files) {
        if (!editable) return
        const fresh = attachments.slice()
        let message = ""
        for (const file of files) {
            if (fresh.some(item => item.source === file.source)) continue
            if (picture && file.video) { message = qsTr("Choose pictures for a photo post."); continue }
            if (fresh.length >= 32) { message = qsTr("Attach at most 32 files."); break }
            fresh.push(file)
        }
        attachments = fresh
        save()
        if (!files.length) message = qsTr("Drop local files here.")
        warning(message)
        field.forceActiveFocus()
        strip.positionViewAtEnd()
    }
    function remove(index) {
        const list = attachments.slice()
        list.splice(index, 1)
        attachments = list
        save()
        warning("")
        field.forceActiveFocus()
    }
    function updateUpload(info) {
        progress = info
        if (info.media && attachments[info.index]) {
            const list = attachments.slice()
            list[info.index] = Object.assign({}, list[info.index], {upload: info.media})
            attachments = list
            save()
        }
        if (info.index !== undefined) strip.positionViewAtIndex(info.index, ListView.Contain)
    }
    function status() {
        if (cancelling) return qsTr("Cancelling…")
        const labels = {
            "Looking up servers": qsTr("Finding your Blossom servers…"),
            "Removing metadata": qsTr("Removing metadata…"),
            "Waiting for signer": qsTr("Approve upload in your signer"),
            "Connecting": qsTr("Connecting…"),
            "mining": qsTr("Computing proof of work…"),
            "Uploading": qsTr("Uploading %1%").arg(progress.percent || 0),
            "Uploaded": qsTr("Uploaded"),
            "Mirroring": qsTr("Mirroring…")
        }
        const label = labels[progress.stage] || qsTr("Waiting for approval…")
        if (attachments.length <= 1 || progress.index === undefined) return label
        return qsTr("%1 of %2 · %3").arg(progress.index + 1).arg(attachments.length).arg(label)
    }
    function sizeLabel(bytes) {
        return bytes < 1048576 ? qsTr("%1 KB").arg(Math.ceil(bytes / 1024))
                               : qsTr("%1 MB").arg((bytes / 1048576).toFixed(1))
    }

    Timer { id: delay; interval: 350; onTriggered: self.save() }
    Component.onDestruction: if (ready && typeof attachmentPicker !== "undefined" && attachmentPicker) save()
    Connections {
        target: attachmentPicker
        function onRestored(account, target, draft) {
            if (account !== self.account || target !== self.target || self.ready) return
            field.text = draft.text || ""
            draftMentions.restore(field.textDocument, draft, self.blue)
            self.draft = draftMentions.snapshot(field.textDocument)
            self.attachments = (draft.attachments || []).filter(file => file.source.startsWith("file:///"))
            if (self.quote) {
                const prefix = self.quote.split("\n").map(line => "> " + line).join("\n") + "\n\n"
                if (!self.text.startsWith(prefix)) field.insert(0, prefix)
            }
            self.ready = true
            self.draft = draftMentions.snapshot(field.textDocument)
            if (self.quote) delay.restart()
            mentions.editedAt = -1
            field.cursorPosition = field.length
            field.forceActiveFocus()
        }
        function onSelected(files) { self.add(files) }
        function onFailed(message) { self.warning(message) }
        function onStorageError(message) { if (self.visible) self.warning(message) }
    }
    Shortcut {
        sequence: "Ctrl+O"
        enabled: self.visible && self.editable && !preview.visible
        onActivated: attachmentPicker.open(self.picture)
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: self.visible && self.canSend && !preview.visible
        onActivated: self.submit()
    }
    Shortcut {
        sequence: "Escape"
        enabled: self.visible && self.uploading && !self.cancelling
        onActivated: self.cancelUpload()
    }
    ColumnLayout {
        anchors.fill: parent
        DropArea {
            id: dropZone
            Layout.fillWidth: true
            Layout.fillHeight: true
            enabled: self.editable
            onEntered: drag => drag.accepted = drag.hasUrls
            onDropped: drop => {
                if (drop.hasUrls) {
                    self.add(attachmentPicker.files(drop.urls))
                    drop.acceptProposedAction()
                }
            }
            Rectangle {
                anchors.fill: parent
                color: "transparent"
                radius: 12
                border.width: dropZone.containsDrag ? 2 : 0
                border.color: self.blue
            }
            ColumnLayout {
                anchors.fill: parent
                ListView {
                    id: strip
                    Layout.fillWidth: true
                    Layout.preferredHeight: self.picture ? Math.min(dropZone.height * 0.62, 210) : 98
                    Layout.maximumHeight: dropZone.height * 0.7
                    visible: count > 0
                    clip: true
                    spacing: 8
                    orientation: ListView.Horizontal
                    model: self.attachments
                    ScrollBar.horizontal: ScrollBar {}
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        required property int index
                        height: strip.height
                        width: self.picture && strip.count === 1 ? strip.width : height
                        color: Qt.rgba(self.ink.r, self.ink.g, self.ink.b, 0.07)
                        radius: 12
                        Image {
                            id: thumb
                            anchors.fill: parent
                            source: tile.modelData.video ? "" : tile.modelData.source
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            autoTransform: true
                            cache: false
                            sourceSize.width: 600
                            sourceSize.height: 420
                        }
                        Label {
                            anchors.centerIn: parent
                            width: parent.width - 8
                            visible: thumb.status !== Image.Ready
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                            horizontalAlignment: Text.AlignHCenter
                            text: tile.modelData.name
                            color: self.ink
                        }
                        ToolButton {
                            anchors.fill: parent
                            Accessible.name: tile.modelData.name
                            ToolTip.text: tile.modelData.name
                            ToolTip.visible: hovered
                            ToolTip.delay: 450
                            onClicked: { preview.index = tile.index; preview.open() }
                            background: Item {}
                        }
                        Label {
                            anchors.bottom: parent.bottom
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: !!tile.modelData.upload
                            color: "white"
                            padding: 3
                            font.pixelSize: 11
                            background: Rectangle { radius: 4; color: "#b0000000" }
                            text: tile.modelData.upload ? "✓ " + self.sizeLabel(tile.modelData.upload.size) : ""
                        }
                        ToolButton {
                            anchors.right: parent.right
                            anchors.margins: 3
                            implicitHeight: 28
                            implicitWidth: 28
                            Accessible.name: qsTr("Remove %1").arg(tile.modelData.name)
                            icon.source: "icons/close.svg"
                            icon.color: "white"
                            icon.width: 16
                            icon.height: 16
                            background: Rectangle { color: "#99000000"; radius: width / 2 }
                            onClicked: self.remove(tile.index)
                        }
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    TextArea {
                        id: field
                        readOnly: !self.editable
                        placeholderText: self.text ? "" : self.picture ? qsTr("Add a caption…") : qsTr("Write a note")
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        color: self.ink
                        font.pixelSize: 17
                        background: Item {}
                        Keys.onPressed: event => mentions.handle(event)
                        onTextChanged: {
                            if (!self.ready) return
                            self.draft = draftMentions.snapshot(textDocument)
                            mentions.edited()
                            delay.restart()
                        }
                    }
                }
            }
        }
        MentionPicker {
            id: mentions
            editor: field
            accent: self.blue
            Layout.fillWidth: true
            available: self.visible && self.editable && !self.sensitive && !preview.visible
            onWarn: message => self.warning(message)
        }
        Label {
            Layout.fillWidth: true
            visible: self.sensitive || self.text.length > 7800
            text: self.sensitive ? qsTr("Remove private keys and connection links to save or send.")
                                 : qsTr("%1 of 8,000 characters").arg(self.text.length)
            color: self.ink
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            ToolButton {
                enabled: self.editable
                Accessible.name: self.picture ? qsTr("Add pictures") : qsTr("Attach pictures or videos")
                ToolTip.text: Accessible.name + " (Ctrl+O)"
                ToolTip.visible: hovered
                icon.source: self.picture ? "icons/photo.svg" : "icons/attach.svg"
                icon.color: self.blue
                onClicked: attachmentPicker.open(self.picture)
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: self.ink
                opacity: 0.8
                text: self.busy ? self.status() : self.attachments.length
                    ? qsTr("Files upload to your Blossom servers when you send.") : ""
            }
            Button {
                visible: self.uploading
                enabled: !self.cancelling
                text: qsTr("Cancel")
                onClicked: self.cancelUpload()
            }
            ToolButton {
                visible: !self.busy
                enabled: self.canSend
                Accessible.name: qsTr("Send")
                ToolTip.text: qsTr("Send (Ctrl+Enter)")
                ToolTip.visible: hovered
                icon.source: "icons/send.svg"
                icon.color: theme.light ? "#ffffff" : "#18232b"
                implicitWidth: 44
                implicitHeight: 44
                background: Rectangle { radius: 22; color: self.blue; opacity: self.canSend ? 1 : 0.35 }
                onClicked: self.submit()
            }
        }
    }
    Popup {
        id: preview
        property int index: 0
        readonly property var file: self.attachments[index] || ({})
        property string error: ""
        readonly property bool audible: false
        readonly property bool audioOnly: false
        readonly property bool paused: false
        readonly property real rate: 1
        readonly property real level: 1
        readonly property int position: 0
        readonly property string token: ""
        readonly property var player: videoLoader.item
        function showClip() {
            if (!player || !file.video) return
            error = ""
            player.started = false
            player.open(preview, file.source)
        }
        onFileChanged: showClip()
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: parent ? parent.width - 36 : 0
        height: parent ? parent.height - 36 : 0
        modal: true
        focus: true
        background: Rectangle { radius: 16; color: "#ed101010" }
        contentItem: Item {
            Keys.onLeftPressed: if (preview.index > 0) preview.index--
            Keys.onRightPressed: if (preview.index + 1 < self.attachments.length) preview.index++
            Image {
                anchors.fill: parent
                anchors.bottomMargin: 36
                source: preview.visible && !preview.file.video ? preview.file.source || "" : ""
                asynchronous: true
                autoTransform: true
                cache: false
                fillMode: Image.PreserveAspectFit
                sourceSize.width: 2048
                sourceSize.height: 2048
            }
            Loader {
                id: videoLoader
                anchors.fill: parent
                anchors.bottomMargin: 36
                active: preview.visible && !!preview.file.video
                source: "ClipPlayer.qml"
                onLoaded: preview.showClip()
            }
            Label {
                anchors.centerIn: parent
                text: videoLoader.active ? preview.error : ""
                color: "white"
            }
            Label {
                anchors.bottom: parent.bottom
                width: parent.width
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                text: preview.file.upload
                    ? qsTr("%1 · %2 → %3").arg(preview.file.name).arg(self.sizeLabel(preview.file.upload.originalSize)).arg(self.sizeLabel(preview.file.upload.size))
                    : preview.file.name || ""
                horizontalAlignment: Text.AlignHCenter
                color: "white"
            }
            TapHandler { onTapped: preview.close() }
        }
        onOpened: contentItem.forceActiveFocus()
    }
}
