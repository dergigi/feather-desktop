pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: inbox
    required property Account session
    required property bool acceptsDrops
    required property bool canCompose
    required property bool linkReady
    required property color blue
    required property color panel
    signal notice(string message)
    signal openLink(string raw, var pointer)
    signal imageRequested(var image, bool upload)
    signal composeRequested(var files, bool upload)
    property var waiting: []
    property string pendingLink: ""
    // The full account snapshot supplies mute and deletion filters.
    readonly property bool canOpen: !!pendingLink && linkReady && !!session.pubkey
        && backend.loggedIn && !!backend.profile.self && !backend.profile.restoring
    onCanOpenChanged: if (canOpen) Qt.callLater(navigate)
    function activate() {
        const window = inbox.Window.window
        if (window.visibility === Window.Minimized) window.showNormal()
        if (!window.active) window.requestActivate()
    }
    function navigate() {
        if (!canOpen) return
        const raw = pendingLink
        const pointer = backend.incomingLink(raw)
        if (pointer.key !== undefined && !pointer.blocked && !pointer.external
                && session.editing && session.uploadingDraft) {
            // Keep the latest pointer until the bridge acknowledges cancellation
            // and the composer has saved any receipts already on their way.
            session.closeDraft()
            return
        }
        pendingLink = ""
        if (pointer.blocked) { notice(qsTr("Your content filters hide this link.")); return }
        if (pointer.key !== undefined) openLink(raw, pointer)
    }
    function acceptLink(raw) {
        activate()
        if (backend.incomingLink(raw).key === undefined) {
            notice(qsTr("Invalid or unsupported Nostr link."))
            return
        }
        pendingLink = raw
    }
    readonly property bool ready: waiting.length > 0 && backend.loggedIn && !!session.pubkey
        && !pendingLink && !session.busy && (session.acceptingFiles || canCompose)

    function discard() { waiting = [] }
    function accept(files) {
        if (session.editing && session.busy && !session.uploadingDraft) {
            notice(qsTr("Wait for this post to finish sending, then share again."))
            return
        }
        // Upload cancellation and the closing transition both stop the editor
        // accepting files. Hold the share until a draft can take it again.
        if (session.acceptingFiles && session.pubkey) { session.attach(files); return }
        const fresh = waiting.slice()
        for (const file of files) {
            if (!fresh.some(item => item.source === file.source)) fresh.push(file)
        }
        if (fresh.length > incomingMedia.maxFiles) {
            notice(qsTr("Queue at most %1 files.").arg(incomingMedia.maxFiles))
            return
        }
        waiting = fresh
    }
    onReadyChanged: if (ready) Qt.callLater(deliver)
    function deliver() {
        if (!ready) return
        const batch = waiting
        discard()
        if (session.editing) session.attach(batch)
        else composeRequested(batch, false)
    }
    Connections {
        target: inbox.session
        function onPubkeyChanged() {
            if (!inbox.session.pubkey) {
                inbox.discard()
                inbox.pendingLink = ""
            }
        }
    }
    Connections {
        target: incomingMedia
        function onLinkReceived(raw) { inbox.acceptLink(raw) }
        function onImagePasted(image, allowUpload) {
            const upload = allowUpload && backend.uploadOnPick
            if (inbox.session.editing) inbox.session.pasteImage(image, upload)
            else if (inbox.canCompose && inbox.session.pubkey && !inbox.session.busy)
                inbox.imageRequested(image, upload)
        }
        function onReceived(urls) {
            inbox.activate()
            inbox.accept(attachmentPicker.files(urls))
        }
        function onRejected(message) { inbox.notice(message) }
    }
    MediaDrop {
        anchors.fill: parent
        enabled: inbox.acceptsDrops
        panel: inbox.panel
        blue: inbox.blue
        acceptPixels: inbox.canCompose && !inbox.session.busy && !!inbox.session.pubkey
        allowUpload: acceptPixels
        onImageDropped: (image, upload) => inbox.imageRequested(image, upload)
        onUploadRequested: files => inbox.composeRequested(files, true)
    }
}
