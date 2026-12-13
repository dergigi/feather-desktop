import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts
import QtQuick.Controls.Material

Item {
    id: self
    required property IdentityDetails identityDetails
    required property color ink
    required property color blue
    required property bool busy
    property string account: ""
    property string target: ""
    property double draftRequest: 0
    property bool ready: false
    // Keep receipts in memory across cut/paste and Undo. Only files still
    // present in the draft are saved, previewed or sent.
    property var localFiles: []
    property var attachments: []
    readonly property var failedServers: {
        const hosts = []
        for (const file of attachments)
            for (const host of file.failedServers || [])
                if (!hosts.includes(host)) hosts.push(host)
        return hosts
    }
    property int batchSize: 0
    readonly property string mirrorWarning: failedServers.length
        ? qsTr("Uploaded, but these servers didn’t confirm a copy: %1").arg(failedServers.join(", ")) : ""
    onLocalFilesChanged: syncAttachments()
    onAttachmentsChanged: completed = false
    // Some Blossom URLs have no extension. Match whole links even when
    // the general preview scanner cannot infer their media type.
    function uploadPositions() {
        const positions = new Map()
        const pattern = /https?:\/\/[^\s<>"']+/gi
        const body = field.text
        let match
        while ((match = pattern.exec(body)) !== null) {
            const url = match[0].replace(/[.,)\]!?…]+$/, "")
            for (const key of url === match[0] ? [url] : [url, match[0]]) {
                if (!positions.has(key)) positions.set(key, [])
                positions.get(key).push(match.index)
            }
        }
        return positions
    }
    function syncAttachments() {
        const positions = localFiles.some(file => file.inText) ? uploadPositions() : null
        const active = localFiles.filter(file => !file.inText || positions.has(file.upload?.url))
        if (active.length !== attachments.length || active.some((file, i) => file !== attachments[i]))
            attachments = active
    }
    property var gifs: []
    readonly property bool previewing: preview.visible
    readonly property bool pickingGif: gifPicker.visible
    property var links: []
    readonly property var matches: ready && !picture && !sensitive && field.length <= 8000
        && field.text.toLowerCase().includes("https://")
        ? attachmentPicker.links(field.text).filter(link => !gifs.some(gif => gif.url === link.source)
            && !attachments.some(file => file.upload?.url === link.source)) : []
    onMatchesChanged: {
        // Editing text before a link moves its spans. Keep existing thumbnail
        // delegates alive until the displayed URLs or their order change.
        if (links.length !== matches.length || matches.some((item, i) => item.source !== links[i].source))
            links = matches
    }
    readonly property var media: attachments.concat(gifs.map(gif => ({
        name: gif.title || qsTr("GIF"), gif: gif
    })), links)
    property var incoming: []
    property bool pickWhenReady: false
    property var progress: ({})
    readonly property int percent: progress.percent ?? -1
    property bool completed: false
    Timer {
        interval: 4000
        running: self.completed && self.visible && Qt.application.state === Qt.ApplicationActive
        onTriggered: self.completed = false
    }
    function uploadComplete() {
        // Only the final bridge acknowledgement ends the batch. Individual
        // servers can report 100% before the next mirror or file starts.
        completed = ready && !cancelling && attachments.some(file => file.source === progress.source && file.upload)
    }
    property bool cancelling: false
    readonly property bool picture: target === "picture"
    readonly property bool editable: ready && !busy
    property var draft: ({})
    readonly property string text: draft.text || ""
    readonly property bool sensitive: /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(text)
    readonly property bool canSend: editable && text.length <= 8000 && !sensitive
        && (media.length > 0 || (!picture && text.trim().length > 0))
    readonly property bool uploading: busy && (progress.stage === "mining" || (attachments.length > 0 && progress.stage !== "signing"))
    required property bool uploadingDraft
    readonly property bool canWrite: ready && (!busy || uploadingDraft)
    readonly property bool pendingFiles: attachments.some(file => !file.upload)
    readonly property bool canUpload: editable && pendingFiles && !sensitive && text.length <= 8000
    signal uploadNow()
    signal submit()
    signal cancelUpload()
    signal warning(string message)

    function openDraft(key, id, selected = "", person = {}, reference = "") {
        preview.index = 0
        completed = false
        ready = false
        account = key
        target = id
        progress = ({})
        cancelling = false
        draftRequest = attachmentPicker.load(key, id, selected, person || {}, reference || "")
    }
    function save() {
        delay.stop()
        if (!ready || sensitive || text.length > 8000) return
        attachmentPicker.save(account, target, text || media.length ? {text, attachments, gifs, mentions: draft.mentions || []} : {})
    }
    function finish(sent) {
        incoming = []
        pickWhenReady = false
        attachmentPicker.cancel()
        if (sent) attachmentPicker.save(account, target, {})
        else save()
        completed = false
        ready = false
        draftRequest = 0
        target = ""
        mentions.editedAt = -1
        field.clear()
        draft = ({})
        localFiles = []
        gifs = []
        gifPicker.close()
        preview.close()
    }
    // Draft restoration runs on a worker. Append only after its text, mentions
    // and saved attachments are back, even for an already open reply.
    function receive(files) {
        if (busy && !uploadingDraft) return
        if (ready) { add(files); return }
        const pending = incoming.slice()
        for (const file of files)
            if (!pending.some(item => item.source === file.source)) pending.push(file)
        if (pending.length > 32) { warning(qsTr("Attach at most 32 files.")); return }
        incoming = pending
    }
    function add(files) {
        if (!canWrite) return
        // The bridge owns a snapshot of the current upload. New files stay
        // local until the author chooses Upload now or Send again.
        const fresh = attachments.slice()
        let message = ""
        for (const file of files) {
            if (fresh.some(item => item.source === file.source)) continue
            if (picture && file.video) { message = qsTr("Choose pictures for a photo post."); continue }
            if (fresh.length + gifs.length >= 32) { warning(qsTr("Attach at most 32 files.")); return }
            fresh.push(file)
        }
        if (fresh.length > attachments.length) {
            // Keep receipts for cut links available to Undo within the draft limit.
            const hidden = localFiles.filter(old => !fresh.some(item => item.source === old.source))
            localFiles = fresh.concat(hidden.slice(0, 32 - gifs.length - fresh.length))
            save()
        }
        if (!files.length) message = qsTr("Drop local files here.")
        warning(message)
        if (!preview.visible) field.forceActiveFocus()
        strip.positionViewAtEnd()
    }
    function attachGif(gif) {
        if (!editable || gifs.some(item => item.url === gif.url) || text.includes(gif.url)) return
        if (attachments.length + gifs.length >= 32) { warning(qsTr("Attach at most 32 files.")); return }
        if (!picture) {
            const suffix = (text.trim() ? "\n" : "") + gif.url
            if (text.replace(/\s+$/, "").length + suffix.length > 8000) {
                warning(qsTr("Shorten the draft to make room for the GIF link."))
                return
            }
            // Editing the tail keeps mention spans earlier in the document.
            const end = field.text.replace(/\s+$/, "").length
            field.remove(end, field.length)
            field.insert(end, suffix)
            field.cursorPosition = field.length
        }
        gifs = gifs.concat([gif])
        save()
        warning("")
        strip.positionViewAtEnd()
    }
    function pruneGifs() {
        if (!picture && gifs.some(item => !text.includes(item.url)))
            gifs = gifs.filter(item => text.includes(item.url))
    }
    function inspect(index) {
        if (!editable || !media[index]) return
        const files = media.map(file => {
            const upload = file.upload
            if (!upload) return file
            let details = uploadSize(upload)
            if (upload.width > 0 && upload.height > 0) details += " · " + upload.width + " × " + upload.height
            return Object.assign({}, file, {details})
        })
        preview.show(files, index)
    }
    function remove(index) {
        const entry = media[index]
        if (!entry || !editable) return
        if (entry.linked) {
            removeLinks(entry.source, matches.find(item => item.source === entry.source)?.positions || [])
            save()
            field.forceActiveFocus()
            return
        }
        if (index >= attachments.length) {
            const item = gifs[index - attachments.length]
            if (!item) return
            gifs = gifs.filter(gif => gif.url !== item.url)
            if (!picture) {
                const at = field.text.lastIndexOf(item.url)
                if (at >= 0) field.remove(at > 0 && field.text[at-1] === "\n" ? at-1 : at, at + item.url.length)
            }
            save()
            warning("")
            field.forceActiveFocus()
            return
        }
        const list = attachments.slice()
        list.splice(index, 1)
        localFiles = list
        if (entry.inText) removeLinks(entry.upload.url, uploadPositions().get(entry.upload.url) || [])
        save()
        warning("")
        field.forceActiveFocus()
    }
    function removeLinks(url, positions) {
        // Work backwards to keep earlier offsets and mention spans intact.
        for (let i = positions.length - 1; i >= 0; --i) {
            let start = positions[i]
            let end = start + url.length
            if (field.getText(start, end) !== url) continue
            if (start > 0 && (end === field.length || /\s/.test(field.text[end])) &&
                /\s/.test(field.text[start - 1])) --start
            else if (!start && /\s/.test(field.text[end])) ++end
            field.remove(start, end)
        }
    }
    function beginUpload() {
        completed = false
        save()
        progress = ({})
        cancelling = false
        batchSize = attachments.length
    }
    function appendUpload(url) {
        if (uploadPositions().has(url)) return true
        const emptyLine = !field.length || field.text.endsWith("\n")
        const suffix = emptyLine ? url + "\n" : "\n" + url
        if (text.length + suffix.length > 8000) {
            warning(qsTr("Shorten the draft to make room for the uploaded links."))
            return false
        }
        // A signer can answer while the author is typing halfway through a reply.
        const cursor = field.cursorPosition
        const start = field.selectionStart, end = field.selectionEnd
        field.insert(field.length, suffix)
        if (start !== end) field.select(cursor === start ? end : start, cursor)
        else field.cursorPosition = emptyLine && cursor === field.length - suffix.length ? field.length : cursor
        return true
    }
    function updateUpload(info) {
        progress = info
        if (info.index === undefined) return
        const source = info.source || attachments[info.index]?.source
        if (source && (info.media || info.failedServers)) {
            const patch = {failedServers: info.failedServers || []}
            if (info.media) {
                patch.upload = info.media
                patch.inText = uploadingDraft && !picture && appendUpload(info.media.url)
            }
            localFiles = localFiles.map(file => file.source === source ? Object.assign({}, file, patch) : file)
            save()
        }
        const index = attachments.findIndex(file => file.source === source)
        if (index >= 0) strip.positionViewAtIndex(index, ListView.Contain)
    }
    function status(compact = false) {
        if (cancelling) return qsTr("Cancelling…")
        const labels = {
            "Looking up servers": qsTr("Finding your Blossom servers…"),
            "Reading attachment": qsTr("Reading attachment…"),
            "Compressing image": qsTr("Compressing image…"),
            "Waiting for server": qsTr("Waiting for server…"),
            "Removing metadata": qsTr("Removing metadata…"),
            "Waiting for signer": qsTr("Approve upload in your signer"),
            "Connecting": qsTr("Connecting…"),
            "mining": qsTr("Computing proof of work…"),
            "Uploading": compact ? qsTr("Uploading…") : qsTr("Uploading %1%").arg(progress.percent || 0),
            "Uploaded": qsTr("Uploaded"),
            "Mirroring": qsTr("Mirroring…")
        }
        const label = labels[progress.stage] || qsTr("Waiting for approval…")
        if (batchSize <= 1 || progress.index === undefined) return label
        return qsTr("%1 of %2 · %3").arg(progress.index + 1).arg(batchSize).arg(label)
    }
    function sizeLabel(bytes) {
        return bytes < 1048576 ? qsTr("%1 KB").arg(Math.ceil(bytes / 1024))
                               : qsTr("%1 MB").arg((bytes / 1048576).toFixed(1))
    }

    function uploadSize(file) {
        const after = sizeLabel(file.size)
        if (!(file.originalSize > file.size)) return after
        const before = sizeLabel(file.originalSize)
        return before === after ? after : qsTr("%1 → %2").arg(before).arg(after)
    }

    Timer { id: delay; interval: 350; onTriggered: self.save() }
    Component.onDestruction: if (ready && typeof attachmentPicker !== "undefined" && attachmentPicker) save()
    Connections {
        target: attachmentPicker
        function onRestored(request, draft) {
            if (request !== self.draftRequest || self.ready) return
            if (draft.unreadable) {
                self.warning(qsTr("Could not read the saved draft."))
                return
            }
            field.text = draft.text || ""
            draftMentions.restore(field.textDocument, draft, self.blue)
            self.draft = draftMentions.snapshot(field.textDocument)
            self.localFiles = (draft.attachments || []).filter(file => file.source.startsWith("file:///"))
            self.gifs = gifSearch.restored(draft.gifs || [])
            self.pruneGifs()
            self.ready = true
            if (draft.prefilled) self.save()
            if (draft.warning) self.warning(draft.warning)
            mentions.editedAt = -1
            field.cursorPosition = Math.max(0, field.length - (draft.tailLength || 0))
            field.forceActiveFocus()
            if (self.incoming.length) {
                self.add(self.incoming)
                self.incoming = []
            }
            if (self.pickWhenReady) {
                self.pickWhenReady = false
                attachmentPicker.open(self.picture)
            }
        }
        function onSelected(files) { self.add(files) }
        function onFailed(message) { self.warning(message) }
        function onStorageError(message) { if (self.visible) self.warning(message) }
    }
    GifPicker {
        id: gifPicker
        onPicked: gif => self.attachGif(gif)
        onChooseFile: attachmentPicker.open(true)
        onClosed: if (self.visible && self.editable) field.forceActiveFocus()
    }
    Shortcut {
        sequence: "Ctrl+M"
        enabled: self.visible && self.editable && self.media.length > 0 && !preview.visible && !gifPicker.visible
        onActivated: self.inspect(Math.max(0, Math.min(preview.index, self.media.length - 1)))
    }
    Shortcut {
        sequence: "Ctrl+G"
        autoRepeat: false
        enabled: self.visible && self.editable && !preview.visible && !gifPicker.visible
        onActivated: gifPicker.open()
    }
    Shortcut {
        sequence: "Ctrl+U"
        autoRepeat: false
        enabled: self.visible && self.canUpload && !preview.visible && !gifPicker.visible
        onActivated: self.uploadNow()
    }
    Shortcut {
        sequence: "Ctrl+O"
        enabled: self.visible && self.canWrite && !preview.visible && !gifPicker.visible
        onActivated: attachmentPicker.open(self.picture)
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        autoRepeat: false
        enabled: self.visible && !preview.visible && !gifPicker.visible
        onActivated: if (self.canSend) self.submit()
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
            onEntered: drag => drag.accepted = self.canWrite && drag.hasUrls
            onDropped: drop => {
                if (self.canWrite && drop.hasUrls) {
                    incomingMedia.receive(drop.urls)
                    drop.accept(Qt.CopyAction)
                }
            }
            Rectangle {
                anchors.fill: parent
                color: "transparent"
                radius: 12
                border.width: dropZone.containsDrag ? 2 : 0
                border.color: self.blue
            }
            GridLayout {
                anchors.fill: parent
                columns: 1
                Item {
                    id: tray
                    Layout.column: 0
                    Layout.row: self.picture ? 0 : 1
                    Layout.fillWidth: true
                    Layout.preferredHeight: self.picture ? (strip.count ? 200 : 180) : 88
                    Layout.maximumHeight: self.picture ? dropZone.height * 0.62 : Math.min(dropZone.height * 0.45, Math.max(48, dropZone.height - 110))
                    visible: self.picture || strip.count > 0
                    ListView {
                        id: strip
                        height: tray.height
                        width: self.picture ? Math.min(Math.max(0, tray.width - addPhoto.width - spacing),
                            Math.max(0, count * (height + spacing) - spacing)) : tray.width
                        enabled: self.editable
                        clip: true
                        spacing: 8
                        orientation: ListView.Horizontal
                        model: self.media
                        ScrollBar.horizontal: ScrollBar {}
                        delegate: Rectangle {
                            id: tile
                            required property var modelData
                            required property int index
                            height: strip.height
                            width: Math.min(height, strip.width)
                            color: Qt.rgba(self.ink.r, self.ink.g, self.ink.b, 0.07)
                            radius: 16
                            Image {
                                id: thumb
                                anchors.fill: parent
                                source: tile.modelData.gif
                                    ? backend.imageSource(tile.modelData.gif.still || tile.modelData.gif.url)
                                    : tile.modelData.video || tile.modelData.linked ? "" : tile.modelData.source
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                autoTransform: true
                                cache: false
                                sourceSize.width: 600
                                sourceSize.height: 420
                            }
                            ControlsImpl.IconImage {
                                anchors.centerIn: parent
                                width: 32; height: 32
                                visible: !!tile.modelData.video || !!tile.modelData.linked
                                source: tile.modelData.video ? "icons/play.svg" : "icons/link.svg"
                                sourceSize: Qt.size(32, 32)
                                opacity: 0.9
                                color: self.ink
                            }
                            Label {
                                anchors.centerIn: parent
                                width: parent.width - 8
                                visible: !tile.modelData.video && !tile.modelData.linked && (thumb.status !== Image.Ready || thumb.implicitWidth <= 1)
                                elide: Text.ElideMiddle
                                textFormat: Text.PlainText
                                horizontalAlignment: Text.AlignHCenter
                                text: tile.modelData.name
                                color: self.ink
                            }
                            Label {
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 5
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width - 8
                                visible: !!tile.modelData.linked && tile.height >= 72
                                text: tile.modelData.host || ""
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                font.pixelSize: 11
                                color: self.ink
                                horizontalAlignment: Text.AlignHCenter
                            }
                            ToolButton {
                                anchors.fill: parent
                                Accessible.name: qsTr("Preview %1").arg(tile.modelData.name)
                                ToolTip.text: tile.modelData.linked ? tile.modelData.host + " · " + tile.modelData.name : tile.modelData.name
                                ToolTip.visible: hovered
                                ToolTip.delay: 450
                                onClicked: self.inspect(tile.index)
                                background: Item {}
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
                                background: Rectangle { color: "#8c1d18"; radius: width / 2 }
                                onClicked: self.remove(tile.index)
                            }
                        }
                    }
                    ToolButton {
                        id: addPhoto
                        visible: self.picture
                        x: strip.count ? strip.width + strip.spacing : 0
                        width: strip.count ? (self.busy ? 152 : 96) : tray.width
                        height: tray.height
                        enabled: self.editable || (self.uploading && !self.cancelling)
                        Accessible.name: self.uploading ? qsTr("Cancel") : qsTr("Add pictures")
                        Accessible.description: self.busy ? self.status() : ""
                        ToolTip.text: self.busy ? self.status() : qsTr("Add pictures") + " (Ctrl+O)"
                        ToolTip.visible: hovered
                        onClicked: self.uploading ? self.cancelUpload() : attachmentPicker.open(true)
                        background: Rectangle {
                            radius: 16
                            color: Qt.rgba(self.ink.r, self.ink.g, self.ink.b, addPhoto.hovered ? 0.12 : 0.07)
                            border.color: addPhoto.visualFocus ? self.blue : "transparent"
                        }
                        icon.source: self.busy ? "" : "icons/plus.svg"
                        icon.width: 28
                        icon.height: 28
                        icon.color: self.blue
                        ColumnLayout {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            visible: self.busy
                            spacing: 3
                            UploadRing {
                                Layout.alignment: Qt.AlignHCenter
                                visible: tray.height >= 74
                                tint: self.blue
                                percent: self.percent
                            }
                            Label {
                                Layout.fillWidth: true
                                text: self.status(tray.height >= 74)
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: tray.height >= 140 ? 3 : 1
                                elide: Text.ElideRight
                                color: self.ink
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                visible: self.progress.size > 0 && tray.height >= 112
                                text: visible ? self.uploadSize(self.progress) : ""
                                font.pixelSize: 11
                                color: self.ink
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                visible: self.uploading && !self.cancelling && tray.height >= 90
                                text: qsTr("Cancel")
                                color: self.blue
                            }
                        }
                    }
                }
                ScrollView {
                    Layout.column: 0
                    Layout.row: self.picture ? 1 : 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    background: Rectangle {
                        radius: 20
                        color: theme.light ? "#e9f2f8" : "#20303b"
                    }
                    TextArea {
                        id: field
                        readOnly: !self.canWrite
                        Accessible.name: self.picture ? qsTr("Add a caption…")
                            : self.target === "compose" ? qsTr("Write a note") : qsTr("Write a reply")
                        leftPadding: 16
                        rightPadding: 16
                        topPadding: 12
                        bottomPadding: 12
                        Label {
                            x: field.leftPadding
                            y: field.topPadding
                            visible: !field.length && !field.inputMethodComposing
                            text: field.Accessible.name
                            font: field.font
                            color: self.ink
                            opacity: 0.6
                        }
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        color: self.ink
                        font.pixelSize: 17
                        background: Item {}
                        Keys.onPressed: event => {
                            // A second compose shortcut must leave the current draft and caret alone.
                            if (event.key === Qt.Key_N && (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)))
                                event.accepted = true
                            else if (selectionStart !== selectionEnd && self.draft.mentions?.length
                                     && (event.matches(StandardKey.Copy) || (self.canWrite && event.matches(StandardKey.Cut)))) {
                                const selected = draftMentions.selection(textDocument, selectionStart, selectionEnd)
                                if (selected) {
                                    backend.copySelection(selected)
                                    if (event.matches(StandardKey.Cut)) remove(selectionStart, selectionEnd)
                                    event.accepted = true
                                }
                            } else if (self.canWrite && event.matches(StandardKey.Paste) && incomingMedia.pasteFiles())
                                event.accepted = true
                            else mentions.handle(event)
                        }
                        function displayMentions() {
                            if (self.ready && !inputMethodComposing && !self.sensitive && self.text.length <= 8000)
                                draftMentions.compact(textDocument, self.blue)
                        }
                        onInputMethodComposingChanged: if (!inputMethodComposing) Qt.callLater(displayMentions)
                        onTextChanged: {
                            if (!self.ready) return
                            const hadMentions = self.draft.mentions?.length
                            self.draft = draftMentions.snapshot(textDocument)
                            if (hadMentions || /(?:npub|nprofile)1/i.test(text)) Qt.callLater(displayMentions)
                            self.syncAttachments()
                            self.pruneGifs()
                            mentions.edited()
                            delay.restart()
                        }
                    }
                }
            }
        }
        MentionPicker {
            id: mentions
            identityDetails: self.identityDetails
            editor: field
            accent: self.blue
            Layout.fillWidth: true
            available: self.visible && self.canWrite && !self.sensitive && !preview.visible && !gifPicker.visible
            onWarn: message => self.warning(message)
        }
        Label {
            Layout.fillWidth: true
            visible: self.sensitive || self.text.length > 7800
            text: self.sensitive ? qsTr("Remove private keys and connection links to save or send.")
                                 : self.text.length > 8000 ? qsTr("Shorten the draft to 8,000 characters to save or send it.")
                                 : qsTr("%1 of 8,000 characters").arg(self.text.length)
            color: self.ink
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !self.busy && self.attachments.length > 0
            Label {
                Layout.fillWidth: true
                color: self.ink
                opacity: 0.8
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                maximumLineCount: 3
                elide: Text.ElideRight
                ToolTip.visible: mirrorHover.hovered && !!self.mirrorWarning
                ToolTip.text: self.mirrorWarning
                HoverHandler { id: mirrorHover }
                text: self.mirrorWarning || (self.pendingFiles ? qsTr("Files become public on Blossom when you upload or send.")
                                        : qsTr("Files uploaded to Blossom. Your draft is still private."))
            }
            Button {
                visible: self.pendingFiles
                enabled: self.canUpload
                text: qsTr("Upload now")
                ToolTip.text: Accessible.name + " (Ctrl+U)"
                ToolTip.visible: hovered
                onClicked: {
                    field.forceActiveFocus()
                    self.uploadNow()
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            ToolButton {
                visible: !self.busy && !self.picture
                enabled: self.editable
                Accessible.name: qsTr("Add a GIF")
                ToolTip.text: Accessible.name + " (Ctrl+G)"
                ToolTip.visible: hovered
                implicitWidth: self.target === "compose" ? 56 : 48
                implicitHeight: implicitWidth
                background: Rectangle { radius: width / 2; color: theme.light ? "#e1f2fc" : "#203846" }
                contentItem: Label {
                    text: qsTr("GIF")
                    font.bold: true
                    color: self.blue
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: gifPicker.open()
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: self.ink
                opacity: 0.8
                horizontalAlignment: Text.AlignRight
                font.pixelSize: self.uploading || self.completed ? 12 : 14
                text: self.completed ? qsTr("Uploaded") + " · 100%"
                    + (self.progress.size > 0 ? "\n" + self.uploadSize(self.progress) : "")
                    : self.picture ? "" : self.busy ? self.status(true)
                    + (self.progress.size > 0 ? "\n" + self.uploadSize(self.progress) : "")
                    : self.links.length ? qsTr("Ctrl+M previews media from linked sites.") : ""
            }
            ToolButton {
                visible: !self.picture && (!self.busy || self.uploadingDraft)
                enabled: self.canWrite
                Accessible.name: qsTr("Attach pictures or videos")
                ToolTip.text: Accessible.name + " (Ctrl+O)"
                ToolTip.visible: hovered
                implicitWidth: self.target === "compose" ? 56 : 48
                implicitHeight: implicitWidth
                background: Rectangle { radius: width / 2; color: theme.light ? "#e1f2fc" : "#203846" }
                icon.source: "icons/photo.svg"
                icon.color: self.blue
                onClicked: attachmentPicker.open(false)
            }
            ToolButton {
                visible: !self.picture && self.uploading
                enabled: !self.cancelling
                Accessible.name: qsTr("Cancel")
                Accessible.description: self.status()
                ToolTip.visible: hovered || visualFocus
                ToolTip.text: qsTr("Cancel") + " (Esc)"
                implicitWidth: self.target === "compose" ? 56 : 48
                implicitHeight: implicitWidth
                background: Rectangle {
                    radius: width / 2
                    color: theme.light ? "#e1f2fc" : "#203846"
                    border.color: parent.visualFocus ? self.blue : "transparent"
                }
                UploadRing {
                    anchors.centerIn: parent
                    percent: self.percent
                    tint: self.blue
                }
                onClicked: self.cancelUpload()
            }
            ToolButton {
                enabled: self.canSend
                Accessible.name: qsTr("Send")
                ToolTip.text: qsTr("Send (Ctrl+Enter)")
                ToolTip.visible: hovered
                BusyIndicator {
                    anchors.centerIn: parent
                    width: 32
                    height: 32
                    running: self.busy
                    readonly property bool mining: running && self.progress.stage === "mining"
                    Material.accent: mining ? "#ff8a00" : self.ink
                    Accessible.name: self.status()
                    RotationAnimator on rotation {
                        running: self.busy && self.progress.stage === "mining"
                        from: 0
                        to: 360
                        duration: 2400
                        loops: Animation.Infinite
                    }
                }
                icon.source: self.busy ? "" : "icons/send.svg"
                icon.color: theme.light ? "#ffffff" : "#18232b"
                implicitWidth: self.target === "compose" ? 56 : 48
                implicitHeight: implicitWidth
                background: Rectangle { radius: width / 2; color: self.blue; opacity: self.canSend ? 1 : 0.35 }
                onClicked: self.submit()
            }
        }
    }
    AttachmentPreview {
        id: preview
        account: self.account
        onClosed: if (self.visible && self.editable) field.forceActiveFocus()
        onRemoveRequested: entry => {
            const index = self.media.findIndex(item => entry.gif ? item.gif?.url === entry.gif.url
                : item.source === entry.source)
            if (index >= 0) self.remove(index)
        }
    }
}
