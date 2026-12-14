import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts
import QtQuick.Dialogs as Dialogs
import QtQuick.Controls.Material as Style

Item {
    id: self
    signal previewNotice(string message)
    required property IdentityDetails identityDetails
    readonly property color surface: theme.light ? "#ffffff" : "#10171c"
    readonly property color secondary: theme.light ? "#e1f2fc" : "#203846"
    readonly property color buttonInk: theme.light ? "#293945" : "#dceffb"
    readonly property int actionSize: target === "compose" || picture ? 56 : 48
    readonly property bool compact: height < 320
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
    property var missingSources: []
    property int previewRevision: 0
    function missingOriginal(file) {
        return !!file.upload && missingSources.includes(file.source)
    }
    property var attachments: []
    readonly property var failedServers: {
        const hosts = []
        for (const file of attachments)
            for (const host of file.failedServers || [])
                if (!hosts.includes(host)) hosts.push(host)
        return hosts
    }
    property var batch: []
    readonly property int batchSize: batch.length
    // Once handed to Blossom, removing a thumbnail cannot stop that file
    // from going public. Keep it in the draft until the batch settles.
    function removable(file) {
        return canWrite && (!uploadingDraft || !batch.includes(file.source))
    }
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
    // A picture post has one imeta tag per public URL. Keep the last
    // occurrence like Android, without merging unconfirmed local files.
    function uniquePictures(files) {
        if (!picture) return files
        const last = new Map()
        files.forEach((file, i) => { if (file.upload?.url) last.set(file.upload.url, i) })
        return files.filter((file, i) => !file.upload?.url || last.get(file.upload.url) === i)
    }
    function syncAttachments() {
        const positions = localFiles.some(file => file.upload || file.inText) ? uploadPositions() : null
        // Once a recovered link is pasted into a note, deleting the link
        // should remove its attachment just like an automatically inserted URL.
        if (!picture && positions?.size) {
            const recovered = file => !file.inText && positions.has(file.upload?.url)
            if (localFiles.some(recovered)) {
                localFiles = localFiles.map(file => recovered(file) ? Object.assign({}, file, {inText: true}) : file)
                return
            }
        }
        const active = localFiles.filter(file => !file.inText || positions.has(file.upload?.url))
        if (active.length !== attachments.length || active.some((file, i) => file !== attachments[i]))
            attachments = active
    }
    property var gifs: []
    readonly property bool previewing: preview.visible
    readonly property bool pickingGif: gifPicker.visible
    property var media: []
    readonly property var matches: ready && !picture && !sensitive && field.length <= 8000
        && field.text.toLowerCase().includes("https://")
        ? attachmentPicker.links(field.text).filter(link => !gifs.some(gif => gif.url === link.source)
            && !attachments.some(file => file.upload?.url === link.source)) : []
    readonly property var gifTiles: gifs.map(gif => ({name: gif.title || qsTr("GIF"), gif}))
    readonly property var orderedMedia: {
        const tiles = attachments.concat(gifTiles, matches)
        // Photo captions don't contain the images. Keep their published order.
        if (picture || tiles.length < 2 || (!attachments.length && !gifTiles.length)) return tiles
        const positions = uploadPositions()
        function offset(tile) {
            if (tile.linked) return tile.positions[0]
            // Pending files follow the text in the order they'll be uploaded.
            return positions.get(tile.gif?.url || tile.upload?.url)?.[0] ?? field.length
        }
        // Qt can reorder equal sort keys. Pending files share an offset,
        // as do multiple uploads that resolved to the same URL.
        if (!positions.size) return tiles
        return tiles.map((tile, index) => ({tile, index, at: offset(tile)}))
            .sort((a, b) => a.at - b.at || a.index - b.index)
            .map(entry => entry.tile)
    }
    onOrderedMediaChanged: {
        // Typing before a link changes its offsets. Keep the thumbnails and
        // scroll position until a file changes or moves relative to another.
        if (media.length !== orderedMedia.length || orderedMedia.some((tile, i) =>
                tile.linked ? tile.source !== media[i].source : tile !== media[i]))
            media = orderedMedia
    }
    property int checkingFiles: 0
    property bool pickWhenReady: false
    property var progress: ({})
    readonly property int percent: progress.percent ?? -1
    property bool completed: false
    Timer {
        interval: 4000
        running: self.completed && self.visible && Application.state === Qt.ApplicationActive
        onTriggered: self.completed = false
    }
    function uploadComplete(success, attachmentFailed) {
        // Only the final bridge acknowledgement ends the batch. Individual
        // servers can report 100% before the next mirror or file starts.
        // Later drops and pastes have their own approval. Never retry a
        // failed batch or keep going after cancellation or signer refusal.
        if (cancelling || (!success && !attachmentFailed)) {
            picked = []
            privatePastes = pasting
        } else if (!success) {
            picked = picked.filter(source => !batch.includes(source))
        }
        completed = success && ready && !cancelling && attachments.some(file => file.source === progress.source && file.upload)
        cancelling = false
        if (picked.length) uploadPicked()
    }
    property bool cancelling: false
    readonly property bool picture: target === "picture"
    readonly property int fileLimit: picture ? 32 - gifs.length : incomingMedia.maxFiles
    readonly property string limitMessage: picture ? qsTr("Attach at most 32 files.")
        : qsTr("Queue at most %1 files.").arg(fileLimit)
    readonly property bool editable: ready && !busy
    property var draft: ({})
    readonly property string text: draft.text || ""
    readonly property bool sensitive: /nsec1[a-z0-9]{58}|(?:bunker|nostr\+walletconnect|nostrconnect):\/\//i.test(text)
    readonly property bool canSave: ready && text.length <= 8000 && !sensitive
    readonly property bool composing: field.inputMethodComposing
    readonly property bool canSend: canSave && !busy && !pasting
        && (media.length > 0 || (!picture && text.trim().length > 0))
    readonly property bool mining: busy && progress.stage === "mining"
    readonly property bool uploading: busy && !mining && attachments.length > 0 && progress.stage !== "signing"
    required property bool uploadingDraft
    readonly property bool canWrite: ready && (!busy || uploadingDraft)
    readonly property bool pendingFiles: attachments.some(file => !file.upload)
    readonly property bool canUpload: editable && pendingFiles && !sensitive && text.length <= 8000
    signal uploadNow(var files)
    // Approval applies only to the current picker, drag or image paste.
    // Keep approval out of saved drafts and external share requests.
    property var picked: []
    function uploadPicked() {
        const batch = attachments.filter(file => !file.upload && picked.includes(file.source))
        picked = []
        if (backend.uploadOnPick && !cancelling && canUpload && batch.length) uploadNow(batch)
    }
    signal submit()
    signal cancelUpload()
    signal warning(string message)

    property int pasting: 0
    property int privatePastes: 0
    onCancellingChanged: if (cancelling) privatePastes = pasting
    function pasteImage(image, upload) {
        if (!draftRequest || cancelling) return
        if (pasting >= 2) { warning(qsTr("Wait for the picture to load.")); return }
        if (ready && attachments.length + pasting >= fileLimit) { warning(limitMessage); return }
        ++pasting
        attachmentPicker.pasteImage(draftRequest, account, target, upload && backend.uploadOnPick, image)
    }
    function openDraft(key, id, selected = "", person = {}, reference = "") {
        checkingFiles = pasting = privatePastes = 0
        picked = []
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
        if (!canSave) return
        attachmentPicker.save(account, target, text || media.length ? {text, attachments, gifs, mentions: draft.mentions || []} : {})
    }
    function finish(sent) {
        batch = []
        picked = []
        pickWhenReady = false
        attachmentPicker.cancel()
        if (sent) attachmentPicker.save(account, target, {})
        else save()
        if (target) attachmentPicker.cleanImages(account, target)
        checkingFiles = pasting = privatePastes = 0
        completed = false
        ready = false
        draftRequest = 0
        target = ""
        mentions.editedAt = -1
        field.clear()
        draft = ({})
        localFiles = []
        missingSources = []
        gifs = []
        gifPicker.close()
        preview.close()
    }
    // File inspection and draft restoration share a worker. Results
    // arrive in order, and only the draft that requested them can add them.
    function receive(files, upload = false) {
        if (!draftRequest || cancelling || (busy && !uploadingDraft) || !files.length) return
        if (checkingFiles + files.length > incomingMedia.maxFiles) {
            warning(qsTr("Queue at most %1 files.").arg(incomingMedia.maxFiles))
            return
        }
        checkingFiles += files.length
        ++pasting
        attachmentPicker.inspectFiles(draftRequest, files, upload && backend.uploadOnPick)
    }
    function finishPaste(upload) {
        --pasting
        const approved = upload && !privatePastes
        if (privatePastes) --privatePastes
        return approved
    }
    function queuePicked(files) {
        const approved = new Set(picked)
        for (const file of files) approved.add(file.source)
        picked = Array.from(approved)
    }
    function add(files, upload = false) {
        if (!canWrite) return false
        const previousCount = attachments.length
        const fresh = attachments.slice()
        let message = ""
        for (const file of files) {
            if (fresh.some(item => item.source === file.source)) continue
            if (picture && file.video) { message = qsTr("Choose pictures for a photo post."); continue }
            if (fresh.length >= fileLimit) { warning(limitMessage); return false }
            fresh.push(file)
        }
        if (fresh.length > previousCount) {
            // Keep receipts for cut links available to Undo within the draft limit.
            const hidden = localFiles.filter(old => !fresh.some(item => item.source === old.source))
            localFiles = fresh.concat(hidden.slice(0, fileLimit - fresh.length))
            save()
        }
        if (!files.length) message = qsTr("Drop local files here.")
        warning(message)
        if (upload && backend.uploadOnPick && canSave && !cancelling) {
            queuePicked(files)
            if (!uploadingDraft && picked.length) uploadPicked()
        }
        if (!preview.visible && !gifPicker.visible) field.forceActiveFocus()
        strip.positionViewAtEnd()
        return true
    }
    function attachGif(gif) {
        if (!canWrite || gifs.some(item => item.url === gif.url) || text.includes(gif.url)) return
        if (gifs.length >= 32 || (picture && attachments.length >= fileLimit)) { warning(qsTr("Attach at most 32 files.")); return }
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
        const index = media.findIndex(tile => tile.gif?.url === gif.url)
        if (index >= 0) strip.positionViewAtIndex(index, ListView.Contain)
    }
    function pruneGifs() {
        if (!picture && gifs.some(item => !text.includes(item.url)))
            gifs = gifs.filter(item => text.includes(item.url))
    }
    function previewFile(file) {
        const upload = file.upload
        if (!upload) return file
        let details = uploadSize(upload)
        if (upload.width > 0 && upload.height > 0) details += " · " + upload.width + " × " + upload.height
        return Object.assign({}, file, {details, missingOriginal: missingOriginal(file)})
    }
    function inspect(index) {
        if (!canWrite || !media[index]) return
        preview.show(media.map(file => previewFile(file)), index)
    }
    function remove(index) {
        const entry = media[index]
        if (!entry || !removable(entry)) return
        if (entry.linked) {
            removeLinks(entry.source, matches.find(item => item.source === entry.source)?.positions || [])
            save()
            field.forceActiveFocus()
            return
        }
        if (entry.gif) {
            const url = entry.gif.url
            gifs = gifs.filter(gif => gif.url !== url)
            if (!picture) removeLinks(url, uploadPositions().get(url) || [])
        } else {
            picked = picked.filter(source => source !== entry.source)
            localFiles = localFiles.filter(file => file.source !== entry.source)
            if (entry.inText) removeLinks(entry.upload.url, uploadPositions().get(entry.upload.url) || [])
        }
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
    function beginUpload(files = attachments) {
        completed = false
        save()
        progress = ({})
        cancelling = false
        batch = files.map(file => file.source)
    }
    function appendUpload(url) {
        if (uploadPositions().has(url)) return true
        const emptyLine = !field.length || field.text.endsWith("\n")
        let suffix = emptyLine ? url + "\n" : "\n" + url
        let tail = field.length
        if (text.length + suffix.length > 8000) {
            // Count signed mention references, but edit only the displayed
            // whitespace. Leave intentional blank lines alone when they fit.
            const trimmed = text.replace(/\s+$/, "")
            suffix = trimmed ? "\n" + url : url
            if (trimmed.length + suffix.length > 8000) {
                warning(qsTr("Shorten the draft to make room for the uploaded links."))
                return false
            }
            tail = field.text.replace(/\s+$/, "").length
        }
        // A signer can answer while the author is typing halfway through a reply.
        const cursor = field.cursorPosition
        const start = Math.min(tail, field.selectionStart), end = Math.min(tail, field.selectionEnd)
        if (tail < field.length) field.remove(tail, field.length)
        field.insert(tail, suffix)
        if (start !== end) field.select(cursor === start ? end : start, cursor)
        else field.cursorPosition = emptyLine && cursor >= tail ? field.length : Math.min(cursor, tail)
        return true
    }
    function updateUpload(info) {
        progress = info
        if (info.index === undefined) return
        const source = info.source || batch[info.index]
        if (source && (info.media || info.failedServers)) {
            const patch = {failedServers: info.failedServers || []}
            if (info.media) {
                patch.upload = info.media
                patch.inText = uploadingDraft && !picture && appendUpload(info.media.url)
                if (uploadingDraft && !picture && !patch.inText && info.index + 1 < batch.length)
                    cancelUpload()
            }
            const updated = localFiles.map(file => file.source === source ? Object.assign({}, file, patch) : file)
            localFiles = uniquePictures(updated)
            if (preview.visible && info.media) {
                const items = preview.files.map(file => file.source === source
                    ? previewFile(Object.assign({}, file, patch)) : file)
                if (picture && localFiles.length < updated.length) {
                    // A second copy can arrive after the preview opened. Keep
                    // the visible picture selected and its Delete target current.
                    const current = items[preview.index]
                    const kept = localFiles.find(file => file.upload?.url === info.media.url)
                    const distinct = uniquePictures(items).map(file => file.upload?.url === info.media.url
                        ? previewFile(kept) : file)
                    const at = distinct.findIndex(item => item === current || (current.upload?.url
                        && item.upload?.url === current.upload.url))
                    if (at >= 0) preview.index = at
                    preview.files = distinct
                } else preview.files = items
            }
            save()
        }
        const index = media.findIndex(file => file.source === source)
        if (index >= 0) strip.positionViewAtIndex(index, ListView.Contain)
    }
    readonly property string uploadLabel: {
        if (!uploading && !completed) return ""
        const values = []
        if (progress.size > 0) values.push(uploadSize(progress))
        if (completed) values.push("100%")
        else if (cancelling || progress.stage === "Waiting for server" || percent < 0)
            values.push(progress.stage === "Waiting for signer" && !cancelling
                ? qsTr("Waiting for signer…") : status())
        else if (batchSize > 1 && progress.index !== undefined)
            values.push((progress.index + 1) + "/" + batchSize)
        return values.join("\n")
    }
    function status() {
        if (cancelling) return qsTr("Cancelling…")
        const labels = {
            "Looking up servers": qsTr("Finding your Blossom servers…"),
            "Reading attachment": qsTr("Reading attachment…"),
            "Checking media format": qsTr("Checking media format…"),
            "Compressing image": qsTr("Compressing image…"),
            "Waiting for server": qsTr("Waiting for server…"),
            "Removing metadata": qsTr("Removing metadata…"),
            "Waiting for signer": qsTr("Approve upload in your signer"),
            "Connecting": qsTr("Connecting…"),
            "mining": qsTr("Computing proof of work…"),
            "Uploading": qsTr("Uploading %1%").arg(progress.percent || 0),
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
    Dialogs.FileDialog {
        id: chooser
        property bool upload: false
        property bool imagesOnly: false
        property double request: 0
        fileMode: Dialogs.FileDialog.OpenFiles
        title: upload ? qsTr("Upload to Blossom") : imagesOnly ? qsTr("Add pictures") : qsTr("Add pictures or videos")
        acceptLabel: upload ? qsTr("Upload publicly") : qsTr("Open")
        nameFilters: [imagesOnly ? qsTr("Pictures (*.jpg *.jpeg *.png *.gif *.webp *.avif *.heic *.heif *.apng)")
                                 : qsTr("Pictures and videos (*.jpg *.jpeg *.png *.gif *.webp *.avif *.heic *.heif *.apng *.mp4 *.mov *.webm *.m4v)"),
                      qsTr("All files (*)")]
        onAccepted: {
            if (request && request === self.draftRequest)
                self.receive(attachmentPicker.files(incomingMedia.localFiles(selectedFiles)), upload)
        }
    }
    Connections {
        target: attachmentPicker
        function onNativeRequested(imagesOnly, upload) {
            if (chooser.visible) return
            chooser.request = self.draftRequest
            chooser.upload = upload
            chooser.imagesOnly = imagesOnly
            chooser.open()
        }
        function onNativeCancelled() {
            chooser.request = 0
            if (chooser.visible) chooser.close()
        }
        function onRestored(request, draft) {
            if (request !== self.draftRequest || self.ready) return
            if (draft.unreadable) {
                self.warning(qsTr("Could not read the saved draft."))
                return
            }
            field.text = draft.text || ""
            draftMentions.restore(field.textDocument, draft, self.blue)
            self.draft = draftMentions.snapshot(field.textDocument)
            self.missingSources = draft.missingSources || []
            const restored = (draft.attachments || []).filter(file => file.source.startsWith("file:///"))
            self.localFiles = self.uniquePictures(restored)
            self.gifs = gifSearch.restored(draft.gifs || [])
            self.pruneGifs()
            self.ready = true
            if (draft.prefilled || self.localFiles.length !== restored.length) self.save()
            if (draft.warning) self.warning(draft.warning)
            mentions.editedAt = -1
            field.cursorPosition = Math.max(0, field.length - (draft.tailLength || 0))
            field.forceActiveFocus()
            if (self.pickWhenReady) {
                self.pickWhenReady = false
                attachmentPicker.open(self.picture, backend.uploadOnPick)
            }
        }
        function onImageReady(request, url, upload) {
            if (request !== self.draftRequest) return
            const approved = self.finishPaste(upload)
            if (!url.toString()) { self.warning(qsTr("Could not add this picture.")); return }
            self.add(attachmentPicker.files([url]), approved)
        }
        function onFilesReady(request, count, files, upload) {
            if (request !== self.draftRequest) return
            self.checkingFiles -= count
            const approved = self.finishPaste(upload)
            if (!files.length) { self.warning(qsTr("Choose local pictures or videos up to 250 MB each.")); return }
            self.add(files, approved)
        }
        function onSelected(files, upload) { self.receive(files, upload) }
        function onFailed(message) { self.warning(message) }
        function onStorageError(message) { if (self.visible) self.warning(message) }
    }
    GifPicker {
        id: gifPicker
        onPicked: gif => self.attachGif(gif)
        onChooseFile: attachmentPicker.open(true, backend.uploadOnPick)
        onClosed: if (self.visible && self.canWrite) field.forceActiveFocus()
    }
    Shortcut {
        sequence: "Ctrl+M"
        enabled: self.visible && self.canWrite && self.media.length > 0 && !preview.visible && !gifPicker.visible
        onActivated: self.inspect(strip.activeFocus ? strip.currentIndex : Math.max(0, Math.min(preview.index, self.media.length - 1)))
    }
    Shortcut {
        sequence: "Ctrl+G"
        autoRepeat: false
        enabled: self.visible && self.canWrite && !preview.visible && !gifPicker.visible
        onActivated: gifPicker.open()
    }
    Shortcut {
        sequence: "Ctrl+U"
        autoRepeat: false
        enabled: self.visible && self.canUpload && !preview.visible && !gifPicker.visible
        onActivated: self.uploadNow(self.attachments.filter(file => !file.upload))
    }
    Shortcut {
        sequence: "Ctrl+O"
        enabled: self.visible && self.canWrite && !preview.visible && !gifPicker.visible
        onActivated: attachmentPicker.open(self.picture, backend.uploadOnPick)
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        autoRepeat: false
        enabled: self.visible && !preview.visible && !gifPicker.visible
        onActivated: if (self.canSend) self.submit()
    }
    Shortcut {
        sequence: "Escape"
        autoRepeat: false
        enabled: self.visible && (self.uploading || self.mining) && !self.cancelling
            && !preview.visible && !gifPicker.visible
        onActivated: self.cancelUpload()
    }
    component ActionButton: ToolButton {
        id: action
        property color fill: self.secondary
        implicitWidth: self.actionSize
        implicitHeight: implicitWidth
        background: Rectangle {
            radius: width / 2
            color: action.fill
            opacity: action.down ? 0.75 : 1
            Rectangle {
                anchors.fill: parent
                anchors.margins: -3
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: self.blue
                visible: action.visualFocus
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: self.compact ? 5 : 12
        Item {
            id: dropZone
            Layout.fillWidth: true
            Layout.fillHeight: true
            MediaDrop {
                anchors.fill: parent
                z: 1
                enabled: self.canWrite
                blue: self.blue
                panel: self.surface
                acceptPixels: !self.cancelling
                allowUpload: self.canSave && !self.cancelling
                onImageDropped: (image, upload) => self.pasteImage(image, upload)
                onUploadRequested: files => self.receive(files, true)
            }
            GridLayout {
                anchors.fill: parent
                columns: 1
                rowSpacing: self.compact ? 5 : 12
                Item {
                    id: tray
                    Layout.column: 0
                    Layout.row: self.picture ? 0 : 1
                    Layout.fillWidth: true
                    readonly property int overhang: strip.count && height >= 56 ? (self.compact ? 14 : 24) : 0
                    readonly property real side: height - overhang
                    Layout.preferredHeight: self.picture ? (strip.count ? 224 : 180) : 112
                    Layout.maximumHeight: self.picture ? dropZone.height * 0.62 : Math.min(dropZone.height * 0.45, Math.max(48, dropZone.height - 110))
                    visible: self.picture || strip.count > 0
                    ListView {
                        id: strip
                        height: tray.height
                        width: self.picture ? Math.min(Math.max(0, tray.width - addPhoto.width - spacing),
                            Math.max(0, count * (tray.side + spacing))) : tray.width
                        enabled: self.canWrite
                        rightMargin: spacing
                        clip: true
                        spacing: 8
                        orientation: ListView.Horizontal
                        model: self.media
                        // Recycled delegates have no stable Tab order.
                        // Enter the strip once and move in visual order.
                        activeFocusOnTab: count > 0
                        keyNavigationEnabled: activeFocus
                        Accessible.role: Accessible.List
                        Accessible.name: self.media[currentIndex]?.name || qsTr("Preview attachments")
                        onActiveFocusChanged: if (activeFocus && count) {
                            currentIndex = Math.max(0, Math.min(currentIndex, count - 1))
                            positionViewAtIndex(currentIndex, ListView.Contain)
                        }
                        Keys.onPressed: event => {
                            if (event.modifiers !== Qt.NoModifier || currentIndex < 0) return
                            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                event.accepted = true
                                if (!event.isAutoRepeat) self.inspect(currentIndex)
                            }
                        }
                        ScrollBar.horizontal: ScrollBar {}
                        WheelHandler {
                            enabled: strip.contentWidth + strip.rightMargin > strip.width
                            onWheel: event => {
                                const delta = event.pixelDelta.y || event.angleDelta.y / 2
                                if (!delta) return
                                const end = strip.originX + strip.contentWidth + strip.rightMargin - strip.width
                                strip.contentX = Math.max(strip.originX, Math.min(end, strip.contentX - delta))
                            }
                        }
                        delegate: Item {
                            id: tile
                            required property var modelData
                            required property int index
                            Accessible.name: modelData.name || ""
                            Accessible.role: Accessible.ListItem
                            Accessible.selected: strip.currentIndex === index
                            Accessible.onPressAction: self.inspect(index)
                            height: strip.height
                            width: Math.min(tray.side, Math.max(0, strip.width - strip.spacing))
                            Rectangle {
                                id: frame
                                anchors.bottom: parent.bottom
                                height: tray.side
                                width: parent.width
                                color: tile.modelData.video ? self.secondary : Qt.rgba(self.ink.r, self.ink.g, self.ink.b, 0.07)
                                radius: 16
                                Image {
                                    id: thumb
                                    anchors.fill: parent
                                    readonly property bool loaded: status === Image.Ready && implicitWidth > 1
                                    source: {
                                        const file = tile.modelData
                                        if (file.gif) return backend.imageSource(file.gif.still || file.gif.url)
                                        if (file.video) return ""
                                        // Never send a draft link to a host just because the user typed it.
                                        if (file.linked || self.missingOriginal(file)) {
                                            const url = file.linked ? file.source : preview.uploadedSource(file.upload)
                                            return backend.imageSource(url) + "/cached/" + self.previewRevision
                                        }
                                        return file.source
                                    }
                                    fillMode: Image.PreserveAspectCrop
                                    clip: true
                                    asynchronous: true
                                    autoTransform: true
                                    cache: false
                                    sourceSize.width: 600
                                    sourceSize.height: 420
                                    // Paint just the corners, including on the software renderer.
                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: -16
                                        radius: frame.radius + 16
                                        color: "transparent"
                                        border.width: 16
                                        border.color: self.surface
                                    }
                                }
                                ControlsImpl.IconImage {
                                    anchors.centerIn: parent
                                    width: 32; height: 32
                                    visible: !!tile.modelData.video || (!!tile.modelData.linked && !thumb.loaded)
                                    source: tile.modelData.video ? "icons/play.svg" : "icons/link.svg"
                                    sourceSize: Qt.size(32, 32)
                                    color: self.buttonInk
                                }
                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width - 8
                                    visible: !tile.modelData.video && !tile.modelData.linked && !thumb.loaded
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
                                    visible: !!tile.modelData.linked && !thumb.loaded && frame.height >= 72
                                    text: tile.modelData.host || ""
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                    font.pixelSize: 11
                                    color: self.ink
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                ToolButton {
                                    anchors.fill: parent
                                    focusPolicy: Qt.NoFocus
                                    Accessible.selected: strip.activeFocus && strip.currentIndex === tile.index
                                    Accessible.name: qsTr("Preview %1").arg(tile.modelData.name)
                                    ToolTip.text: tile.modelData.linked ? tile.modelData.host + " · " + tile.modelData.name : tile.modelData.name
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 450
                                    onClicked: self.inspect(tile.index)
                                    background: Rectangle {
                                        color: "transparent"
                                        radius: frame.radius
                                        border.width: strip.activeFocus && strip.currentIndex === tile.index ? 3 : 0
                                        border.color: self.blue
                                    }
                                }
                                // The upload succeeded but its link has no place
                                // in the text, for example after a full draft.
                                ToolButton {
                                    anchors.left: parent.left
                                    anchors.bottom: parent.bottom
                                    implicitHeight: 32
                                    implicitWidth: 32
                                    visible: !self.picture && !tile.modelData.inText
                                        && !!tile.modelData.upload?.url?.startsWith("https://")
                                    focusPolicy: Qt.NoFocus
                                    Accessible.name: qsTr("Copy uploaded link")
                                    ToolTip.text: Accessible.name
                                    ToolTip.visible: hovered
                                    icon.source: "icons/copy.svg"
                                    icon.color: "white"
                                    icon.width: 17
                                    icon.height: 17
                                    background: Rectangle { radius: 16; color: "#cc18232b" }
                                    onClicked: preview.copyReceipt(tile.modelData.upload)
                                }
                                ToolButton {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.topMargin: Math.max(-14, -tray.overhang)
                                    anchors.rightMargin: -strip.spacing
                                    implicitHeight: 28
                                    implicitWidth: 28
                                    visible: self.removable(tile.modelData)
                                    focusPolicy: Qt.NoFocus
                                    Accessible.name: qsTr("Remove %1").arg(tile.modelData.name)
                                    icon.source: "icons/close.svg"
                                    icon.color: "white"
                                    icon.width: 18
                                    icon.height: 18
                                    background: Rectangle { color: "#8c1d18"; radius: width / 2 }
                                    onClicked: self.remove(tile.index)
                                }
                            }
                        }
                    }
                    ToolButton {
                        id: addPhoto
                        visible: self.picture
                        x: strip.count ? strip.width + strip.spacing : 0
                        width: strip.count ? 96 : tray.width
                        y: tray.overhang
                        height: tray.side
                        enabled: self.editable || (self.uploading && !self.cancelling)
                        Accessible.name: self.uploading ? qsTr("Cancel") : backend.uploadOnPick ? qsTr("Upload publicly") : qsTr("Add pictures")
                        Accessible.description: self.busy ? self.status() : ""
                        ToolTip.text: Accessible.name + (self.uploading ? " (Esc)" : " (Ctrl+O)")
                        ToolTip.visible: hovered
                        onClicked: self.uploading ? self.cancelUpload() : attachmentPicker.open(true, backend.uploadOnPick)
                        background: Rectangle {
                            radius: 16
                            color: Qt.rgba(self.ink.r, self.ink.g, self.ink.b, addPhoto.hovered ? 0.12 : 0.07)
                            border.color: addPhoto.visualFocus ? self.blue : "transparent"
                        }
                        icon.source: self.uploading ? "" : "icons/plus.svg"
                        icon.width: 28
                        icon.height: 28
                        icon.color: self.blue
                        readonly property bool showStatus: self.uploading && height >= 128
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 8
                            visible: self.uploading
                            spacing: 6
                            UploadRing {
                                anchors.horizontalCenter: parent.horizontalCenter
                                tint: self.blue
                                percent: self.percent
                            }
                            Label {
                                visible: addPhoto.showStatus
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                font.pixelSize: 11
                                color: self.ink
                                opacity: 0.8
                                wrapMode: Text.Wrap
                                maximumLineCount: 4
                                elide: Text.ElideRight
                                text: self.uploadLabel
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
                        color: theme.light ? "#eaf4fa" : "#20303b"
                    }
                    TextArea {
                        id: field
                        readOnly: !self.canWrite
                        Accessible.description: mentions.status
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
                        font.pixelSize: Math.max(14, Application.font.pixelSize)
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
                            } else if (self.canWrite && event.matches(StandardKey.Paste) && incomingMedia.pasteFiles(true))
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
        Label {
            Layout.fillWidth: true
            visible: !self.busy && !!text
            text: self.mirrorWarning
            color: self.ink
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            maximumLineCount: 3
            elide: Text.ElideRight
            ToolTip.visible: mirrorHover.hovered
            ToolTip.text: text
            HoverHandler { id: mirrorHover }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: width < 400 ? 8 : 12
            ActionButton {
                visible: !self.picture && (!self.busy || self.uploadingDraft)
                enabled: self.canWrite
                Accessible.name: qsTr("Add a GIF")
                ToolTip.text: Accessible.name + " (Ctrl+G)"
                ToolTip.visible: hovered
                contentItem: Label {
                    text: qsTr("GIF")
                    font.bold: true
                    color: self.buttonInk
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
                font.pixelSize: 11
                Layout.minimumWidth: 0
                maximumLineCount: 3
                elide: Text.ElideRight
                text: self.picture && addPhoto.showStatus ? "" : self.uploadLabel
            }
            ActionButton {
                visible: !self.busy && self.pendingFiles
                enabled: self.canUpload
                Accessible.name: qsTr("Upload now")
                Accessible.description: qsTr("Files become public on Blossom when you upload or send.")
                ToolTip.text: Accessible.name + " (Ctrl+U)\n" + Accessible.description
                ToolTip.visible: hovered || visualFocus
                icon.source: "icons/upload.svg"
                icon.color: self.buttonInk
                onClicked: {
                    field.forceActiveFocus()
                    self.uploadNow(self.attachments.filter(file => !file.upload))
                }
            }
            ActionButton {
                visible: !self.picture && (!self.busy || self.uploadingDraft)
                enabled: self.canWrite
                Accessible.name: backend.uploadOnPick ? qsTr("Upload publicly") : qsTr("Attach pictures or videos")
                ToolTip.text: Accessible.name + " (Ctrl+O)"
                ToolTip.visible: hovered
                icon.source: "icons/photo.svg"
                icon.color: self.buttonInk
                onClicked: attachmentPicker.open(false, backend.uploadOnPick)
            }
            ActionButton {
                id: cancelButton
                visible: !self.picture && self.uploading
                enabled: !self.cancelling
                Accessible.name: qsTr("Cancel")
                Accessible.description: self.status()
                ToolTip.visible: hovered || visualFocus
                ToolTip.text: qsTr("Cancel") + " (Esc)"
                UploadRing {
                    anchors.centerIn: parent
                    percent: self.percent
                    tint: self.blue
                }
                onClicked: self.cancelUpload()
            }
            ActionButton {
                enabled: self.canSend || (self.mining && !self.cancelling)
                Accessible.name: self.mining ? qsTr("Cancel") : qsTr("Send")
                ToolTip.text: self.mining ? qsTr("Cancel") + " (Esc)" : qsTr("Send (Ctrl+Enter)")
                ToolTip.visible: hovered
                BusyIndicator {
                    anchors.centerIn: parent
                    width: 24
                    height: 24
                    running: self.busy && !self.uploading
                    Style.Material.accent: self.mining ? "#ff8a00" : self.ink
                    Accessible.name: self.status()
                    RotationAnimator on rotation {
                        running: self.mining && Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion
                        from: 0
                        to: 360
                        duration: 2400
                        loops: Animation.Infinite
                    }
                }
                icon.source: self.busy && !self.uploading ? "" : "icons/send.svg"
                icon.color: self.canSend ? (theme.light ? "#ffffff" : "#082f46") : Qt.alpha(self.ink, 0.38)
                fill: self.canSend ? self.blue : Qt.alpha(self.ink, 0.12)
                onClicked: self.mining ? self.cancelUpload() : self.submit()
            }
        }
    }
    AttachmentPreview {
        id: preview
        account: self.account
        removable: self.removable(preview.file)
        onNotice: message => self.previewNotice(message)
        onClosed: {
            ++self.previewRevision
            if (self.visible && self.canWrite) field.forceActiveFocus()
        }
        onRemoveRequested: entry => {
            const index = self.media.findIndex(item => entry.gif ? item.gif?.url === entry.gif.url
                : item.source === entry.source)
            if (index >= 0) self.remove(index)
        }
    }
}
