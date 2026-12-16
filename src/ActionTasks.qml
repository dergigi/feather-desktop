pragma ComponentBehavior: Bound
import QtQuick
import "NoticeContext.js" as NoticeContext

// Hold the original target until the reader has persisted the signed event.
// The user can open a different note or editor while Amber is responding.
Item {
    id: tasks
    required property string owner
    required property var bridge
    signal notice(string message, bool warning, string details)
    signal voted(var event)
    signal payments(var history)
    signal zapConfirmed(string id)
    property int serial: 0
    property var jobs: []
    readonly property var zaps: jobs.filter(job => job.lane === "zap").map(job => job.id)
    onOwnerChanged: jobs = []

    function pending(lane, id) {
        return jobs.some(job => job.lane === lane && job.id === id)
    }
    // Capture only public source context before the sheet closes. A later
    // response may arrive after the user has moved to another note.
    function context(action, row, sats) {
        const name = NoticeContext.profileName(row.author, row.name)
        const snippet = NoticeContext.preview(row.text || row.title || row.original?.content)
        const source = (action === "vote" ? qsTr("poll by %1") : qsTr("note by %1")).arg(name)
            + (snippet ? " “" + snippet + "”" : " (" + NoticeContext.shortKey(row.id) + ")")
        let operation
        switch (action) {
        case "zap":
        case "reviewZap": operation = qsTr("%1-sat zap on %2").arg(sats).arg(source); break
        case "vote": operation = qsTr("Vote on %1").arg(source); break
        case "repost": operation = qsTr("Repost %1").arg(source); break
        case "undoRepost": operation = qsTr("Remove repost of %1").arg(source); break
        case "undoReaction": operation = qsTr("Remove reaction to %1").arg(source); break
        default: operation = qsTr("React to %1").arg(source)
        }
        return {action, operation, id: row.id, author: row.author, name}
    }
    function failure(target, reason, zapFailure) {
        const message = target.operation + ": " + reason
        const recipient = zapFailure?.recipient
        const step = zapFailure?.step || target.action
        const details = message + "\n\nStep: " + step + "\nEvent: " + target.id
            + "\nAuthor: " + target.author + (recipient ? "\nRecipient: " + recipient : "")
            + (zapFailure ? "\nFeather Desktop " + Qt.application.version + "\nTime: " + new Date().toISOString() : "")
            + (zapFailure?.details ? "\n" + zapFailure.details : "")
        if (recipient && zapFailure.missingAddress) {
            const name = NoticeContext.profileName(recipient,
                zapFailure.name || (recipient === target.author ? target.name : ""))
            notice(qsTr("Can't zap %1 (no Lightning address)").arg(name), true, details)
        } else notice(message, true, details)
    }
    function submit(request, choice, row, sats) {
        const action = request.action
        const lane = ["react", "undoReaction"].includes(action) ? "reaction"
            : ["repost", "undoRepost"].includes(action) ? "repost" : action
        const limit = {reaction: 64, repost: 32, vote: 8, zap: 32}[lane]
        const id = request.row.id
        const key = lane === "reaction" ? choice : ""
        const queued = jobs.filter(job => job.lane === lane)
        if (!owner || !id || !limit) return false
        const target = context(action, row, sats)
        if (queued.length >= limit || queued.some(job => job.id === id && job.key === key)) {
            failure(target, qsTr("Wait for pending actions to finish."))
            return false
        }
        const ticket = String(++serial)
        jobs = jobs.concat([{ticket, lane, id, key, target, original: request.row.original}])
        bridge.send(Object.assign(request, {ticket, owner, background: true}))
        return true
    }
    function finish(ticket) {
        jobs = jobs.filter(job => job.ticket !== ticket)
    }
    Connections {
        target: tasks.bridge
        function onResult(data) {
            const result = data.actionResult
            if (!result || result.owner !== tasks.owner) return
            const job = tasks.jobs.find(item => item.ticket === result.ticket)
            if (!job || job.delivery) return
            if (result.delivery && result.delivery.pubkey === tasks.owner && job.original?.id === job.id) {
                job.delivery = result.delivery.id
                backend.enqueue(result.delivery, job.original)
                return
            }
            tasks.finish(job.ticket)
            if (result.history) tasks.payments(result.history)
            if (result.error) tasks.failure(job.target, result.error, result.zapFailure)
            else if (result.full) {
                tasks.failure(job.target, qsTr("Wait for pending actions to finish."))
            } else if (result.sent) {
                if (job.lane === "vote" && result.event?.kind === 1018 && result.event.pubkey === tasks.owner)
                    tasks.voted(result.event)
                if (job.lane === "zap") tasks.zapConfirmed(job.id)
                else tasks.notice(result.sent, false, "")
            } else tasks.failure(job.target, qsTr("Couldn’t confirm the action."))
        }
    }
    Connections {
        target: backend
        function onQueued(id, saved) {
            const job = tasks.jobs.find(item => item.delivery === id)
            if (!job) return
            tasks.finish(job.ticket)
            if (!saved) tasks.failure(job.target, qsTr("Couldn’t save to the delivery queue."))
        }
    }
}
