pragma ComponentBehavior: Bound
import QtQuick

// Queue user intentions. Only the head gets a snapshot, immediately before
// dispatch. The bridge independently refreshes and verifies each version.
Item {
    id: edits
    required property string owner
    required property bool paused
    required property var bridge
    property int serial: 0
    property var queue: []
    property string ticket: ""
    property bool confirmCreate: false
    property string message: ""
    property var undo: null
    property var contacts: null
    property var committed: []
    property string snapshot: ""
    readonly property var head: queue[0]
    readonly property var pendingFollows: queue.filter(e => e.kind === 3).map(e => e.target)
    readonly property var pendingMutes: queue.filter(e => e.kind === 10000 && e.tag === "p").map(e => e.target)
    readonly property var following: contacts?.keys || backend.profile.following || []
    readonly property var words: {
        const entries = new Set(backend.profile.words || [])
        for (const edit of committed.concat(queue)) {
            if (edit.tag !== "word") continue
            if (edit.add) entries.add(edit.target)
            else entries.delete(edit.target)
        }
        return Array.from(entries).sort()
    }
    readonly property string status: message || (!head ? "" : head.tag === "word"
        ? qsTr("Syncing muted words…") : head.kind === 3 ? qsTr("Syncing follows…") : qsTr("Syncing mutes…"))

    onOwnerChanged: {
        contacts = null
        cancel(false)
    }
    function cancel(revert = true) {
        // A locked keyring can prevent logout. Drop unsent edits and restore
        // optimistic account mutes even if the owner stays signed in.
        if (revert) for (const key of pendingMutes) backend.previewMute(key, -1)
        ticket = ""
        queue = []
        committed = []
        undo = null
        confirmCreate = false
        message = ""
        snapshot = ""
        clear.stop()
        resume.stop()
    }
    onPausedChanged: if (!paused) resume.restart()
    Timer { id: resume; interval: 50; onTriggered: edits.dispatch() }
    Timer { id: clear; interval: 6500; onTriggered: { edits.message = ""; edits.undo = null } }
    function notify(text, reverse = null) {
        undo = reverse
        message = text
        clear.restart()
    }
    function reverse() {
        const previous = undo
        if (!previous) return
        if (enqueue(3, "p", previous.target, true, previous.label)) notify(qsTr("Following again…"))
    }
    function enqueue(kind, tag, target, add, label) {
        if (!owner || !bridge || bridge.preview || !target || (tag === "p" && target === owner)) return false
        if (tag === "word" && add && (target.length > 256 || /nsec1/i.test(target))) {
            notify(qsTr("Choose a shorter phrase without a private key."))
            return false
        }
        if (tag === "p" && (kind === 3 ? pendingFollows : pendingMutes).includes(target)) return false
        if (queue.filter(e => e.kind === kind && e.tag === tag).length >= 16) {
            notify(qsTr("16 changes are pending. Try again when one finishes."))
            return false
        }
        if (kind === 10000 && tag === "p") backend.previewMute(target, add ? 1 : 0)
        if (kind === 3 && undo?.target === target) notify("")
        queue = queue.concat([{kind, tag, target, add, label}])
        dispatch()
        return true
    }
    function version() {
        const lists = backend.profile.lists || {}
        return Object.keys(lists).sort().map(key => lists[key].id).join(",")
    }
    function dispatch() {
        if (paused || !owner || !head || ticket || confirmCreate) return
        ticket = String(++serial)
        snapshot = version()
        bridge.send({action: "changeEntry", owner, ticket, value: {
            kind: head.kind, tag: head.tag, target: head.target, add: head.add,
            allowCreate: !!head.allowCreate, known: backend.profile.lists || {}
        }})
    }
    function decide(create) {
        if (!confirmCreate || !head) return
        confirmCreate = false
        queue = create ? [Object.assign({}, head, {allowCreate: true})].concat(queue.slice(1)) : queue.slice(1)
        resume.restart()
    }
    function newer(a, b) {
        return a && (!b || a.created_at > b.created_at || (a.created_at === b.created_at && a.id < b.id))
    }
    function adopt(event, keys) {
        if (event?.kind !== 3 || event.pubkey !== owner || !newer(event, contacts)) return
        contacts = {id: event.id, created_at: event.created_at,
            keys: keys || Array.from(new Set(event.tags.filter(t => t[0] === "p" && /^[a-f0-9]{64}$/i.test(t[1]))
                .map(t => t[1].toLowerCase()))).sort()}
    }
    function reconcile() {
        const profile = backend.profile
        const lists = profile.lists || {}
        adopt(lists["3"], profile.following)
        if (committed.length) {
            const mute = lists["10000"] || lists["30000"]
            committed = committed.filter(edit => !newer(mute, edit) &&
                !(mute?.id === edit.id && !!profile.words?.includes(edit.target) === edit.add))
        }
        if (ticket && snapshot !== version()) {
            snapshot = version()
            bridge.send({action: "listSnapshot", value: lists})
        }
    }
    Connections {
        target: backend
        function onChanged() { edits.reconcile() }
    }
    Connections {
        target: edits.bridge
        function onResult(data) {
            const result = data.listEdit
            if (!result || !edits.ticket || result.ticket !== edits.ticket || result.owner !== edits.owner) return
            edits.accept(result)
        }
    }
    function accept(result) {
        if (result.discovered) {
            adopt(result.discovered)
            backend.published(result.discovered)
            return
        }
        ticket = ""
        if (result.wait) { resume.restart(); return }
        const edit = head
        if (result.missing && edit.kind === 3 && edit.add) {
            confirmCreate = true
            return
        }
        const event = result.event
        if (result.error || result.missing || !event || event.pubkey !== owner) {
            notify(result.error || qsTr("No list found. Nothing was changed."))
        } else {
            if (edit.tag === "word") {
                committed = committed.filter(item => item.target !== edit.target).concat([
                    {tag: edit.tag, target: edit.target, add: edit.add, id: event.id, created_at: event.created_at}
                ])
            }
            adopt(event)
            backend.published(event)
            if (result.privateTags) backend.unlock(event.id, result.privateTags)
            if (edit.kind === 3 && !edit.add) notify(qsTr("Unfollowed %1").arg(edit.label), edit)
            else if (!undo && queue.length === 1) notify(qsTr("List updated"))
        }
        if (edit.kind === 10000 && edit.tag === "p") backend.previewMute(edit.target, -1)
        queue = queue.slice(1)
        reconcile()
        resume.restart()
    }
}
