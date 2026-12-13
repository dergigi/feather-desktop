pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Item {
    id: inbox
    required property Account session
    required property bool quiet
    required property color blue
    required property color panel
    signal notice(string message)
    signal openLink(string raw, var pointer)
    property var waiting: []
    property string pendingLink: ""
    // Wait for this account's first snapshot so mute and deletion filters
    // are in place. A file handoff takes precedence until its editor closes.
    readonly property bool canOpen: !!pendingLink && !waiting.length && quiet
        && !!session.pubkey && !session.busy && backend.loggedIn && !!backend.profile.self
    onCanOpenChanged: if (canOpen) Qt.callLater(navigate)
    function activate() {
        const window = inbox.Window.window
        if (window.visibility === Window.Minimized) window.showNormal()
        if (!window.active) window.requestActivate()
    }
    function navigate() {
        if (!canOpen) return
        const raw = pendingLink
        pendingLink = ""
        const pointer = backend.incomingLink(raw)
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
        if (canOpen) Qt.callLater(navigate)
        else if (session.active && session.pubkey) notice(qsTr("The link will open when you return to the reader."))
    }
    readonly property bool ready: waiting.length > 0 && backend.loggedIn && !!session.pubkey
        && !session.busy && (session.editing || quiet)

    function discard() { waiting = [] }
    function accept(files) {
        if (session.editing && session.busy) {
            notice(qsTr("Wait for this post to finish sending, then share again."))
            return
        }
        if (session.editing && session.pubkey) { session.attach(files); return }
        const fresh = waiting.slice()
        for (const file of files) {
            if (!fresh.some(item => item.source === file.source)) fresh.push(file)
        }
        if (fresh.length > 32) {
            notice(qsTr("Attach at most 32 files."))
            return
        }
        waiting = fresh
        if (!ready && backend.loggedIn) notice(qsTr("Return to the feed to attach your files."))
    }
    onReadyChanged: if (ready) Qt.callLater(deliver)
    function deliver() {
        if (!ready) return
        const batch = waiting
        discard()
        session.attach(batch)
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
        function onReceived(urls) {
            inbox.activate()
            inbox.accept(attachmentPicker.files(urls))
        }
        function onRejected(message) { inbox.notice(message) }
    }
    DropArea {
        id: drop
        anchors.fill: parent
        enabled: inbox.quiet
        onEntered: drag => drag.accepted = drag.hasUrls
        onDropped: event => {
            incomingMedia.receive(event.urls)
            event.accept(Qt.CopyAction)
        }
        Rectangle {
            visible: drop.containsDrag
            anchors.fill: parent
            anchors.margins: 10
            radius: 18
            color: Qt.alpha(inbox.panel, 0.94)
            border.color: inbox.blue
            border.width: 2
            Label {
                anchors.centerIn: parent
                color: inbox.blue
                text: qsTr("Drop a Nostr link, pictures or videos here")
            }
        }
    }
}
