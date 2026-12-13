pragma ComponentBehavior: Bound
import QtQuick
import "NoticeContext.js" as NoticeContext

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
    required property NoticeStack noticeStack
    property var contacts: null
    property var committed: []
    property string snapshot: ""
    readonly property var head: queue[0]
    readonly property var pendingFollows: queue.filter(e => e.kind === 3).map(e => e.target)
    readonly property var pendingMutes: queue.filter(e => e.kind === 10000 && e.tag === "p").map(e => e.target)
    readonly property var following: contacts?.keys || backend.profile.following || []
    // Send only the most recent intent per phrase. Keep signed list data
    // independent so an optimistic preview cannot confirm its own edit.
    function previewWords() {
        if (!owner) return
        const intents = new Map()
        for (const edit of committed.concat(queue))
            if (edit.tag === "word") intents.set(edit.target, edit.add)
        const additions = [], removals = []
        intents.forEach((add, word) => (add ? additions : removals).push(word))
        backend.previewWords(owner, additions, removals)
    }
    onQueueChanged: Qt.callLater(previewWords)
    onCommittedChanged: Qt.callLater(previewWords)
    readonly property var words: {
        const entries = new Set(backend.profile.words || [])
        for (const edit of committed.concat(queue)) {
            if (edit.tag !== "word") continue
            if (edit.add) entries.add(edit.target)
            else entries.delete(edit.target)
        }
        return Array.from(entries).sort()
    }
    readonly property string status: !head ? "" : head.tag === "word"
        ? qsTr("Syncing muted words…") : head.kind === 3 ? qsTr("Syncing follows…") : qsTr("Syncing mutes…")

    onOwnerChanged: {
        contacts = null
        cancel(false)
    }
    function cancel(revert = true) {
        // A locked keyring can prevent logout. Drop unsent edits and restore
        // optimistic account mutes even if the owner stays signed in.
        if (revert) for (const key of pendingMutes) backend.previewMute(key, -1)
        for (const edit of queue) dismissPending(edit)
        ticket = ""
        queue = []
        committed = []
        confirmCreate = false
        snapshot = ""
        resume.stop()
    }
    onPausedChanged: if (!paused) resume.restart()
    Timer { id: resume; interval: 50; onTriggered: edits.dispatch() }
    function reverse(edit) {
        if (!edit || edit.owner !== owner || edit.kind !== 3 || edit.add) return
        if (following.includes(edit.target)) {
            noticeStack.invalidate("undo", edit.target)
            return
        }
        enqueue(3, "p", edit.target, true, edit.label)
    }
    function failure(edit, reason) {
        let action
        if (edit.kind === 3) action = edit.add ? qsTr("Follow %1") : qsTr("Unfollow %1")
        else if (edit.tag === "word") action = edit.add ? qsTr("Mute word “%1”") : qsTr("Unmute word “%1”")
        else action = edit.add ? qsTr("Mute %1") : qsTr("Unmute %1")
        const message = action.arg(edit.label) + ": " + reason
        // Keep private mute phrases out of clipboard diagnostics.
        const details = edit.tag === "word" ? "" : message + "\n\n" + qsTr("Target: %1").arg(edit.target)
        noticeStack.push(message, true, details, null)
    }
    function showPending(edit) {
        if (edit.kind === 3 && edit.tag === "p" && edit.add)
            edit.pendingNotice = noticeStack.push(qsTr("Following %1…").arg(edit.label))
    }
    function dismissPending(edit) {
        if (edit.pendingNotice) noticeStack.dismiss(edit.pendingNotice)
    }
    function enqueue(kind, tag, target, add, label) {
        if (!owner || !bridge || bridge.preview || !target || (tag === "p" && target === owner)) return false
        if (tag === "word" && add && (target.length > 256 || /nsec1/i.test(target))) {
            noticeStack.push(qsTr("Choose a shorter phrase without a private key."), true, "", null)
            return false
        }
        if (tag === "word" && words.includes(target) === add) return true
        if (tag === "p" && (kind === 3 ? pendingFollows : pendingMutes).includes(target)) return false
        const name = tag === "word" ? NoticeContext.preview(target) || qsTr("private phrase")
            : NoticeContext.profileName(target, label === target ? "" : label)
        const edit = {owner, kind, tag, target, add, label: name}
        if (queue.filter(e => e.kind === kind && e.tag === tag).length >= 16) {
            failure(edit, qsTr("16 changes are pending. Try again when one finishes."))
            return false
        }
        if (kind === 10000 && tag === "p") backend.previewMute(target, add ? 1 : 0)
        if (kind === 3) noticeStack.invalidate("undo", target)
        showPending(edit)
        queue = queue.concat([edit])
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
        if (create) {
            const retry = Object.assign({}, head, {allowCreate: true})
            showPending(retry)
            queue = [retry].concat(queue.slice(1))
        } else queue = queue.slice(1)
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
        dismissPending(edit)
        if (result.missing && edit.kind === 3 && edit.add) {
            confirmCreate = true
            return
        }
        const event = result.event
        if (result.error || result.missing || !event || event.pubkey !== owner) {
            failure(edit, result.error || qsTr("No list found. Nothing was changed."))
        } else {
            if (edit.tag === "word") {
                committed = committed.filter(item => item.target !== edit.target).concat([
                    {tag: edit.tag, target: edit.target, add: edit.add, id: event.id, created_at: event.created_at}
                ])
            }
            adopt(event)
            backend.published(event)
            if (result.privateTags) backend.unlock(event.id, result.privateTags)
            if (edit.kind === 3 && edit.tag === "p" && edit.add && following.includes(edit.target))
                noticeStack.push(qsTr("Followed %1").arg(edit.label))
            else if (edit.kind === 3 && !edit.add && !following.includes(edit.target))
                noticeStack.push(qsTr("Unfollowed %1").arg(edit.label), false, "", edit)
        }
        if (edit.kind === 10000 && edit.tag === "p") backend.previewMute(edit.target, -1)
        queue = queue.slice(1)
        reconcile()
        resume.restart()
    }
}
