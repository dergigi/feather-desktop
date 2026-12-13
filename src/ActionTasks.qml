pragma ComponentBehavior: Bound
import QtQuick

// Hold the original target until the reader has persisted the signed event.
// The user can open a different note or editor while Amber is responding.
Item {
    id: tasks
    required property string owner
    required property var bridge
    signal notice(string message)
    signal voted(var event)
    signal payments(var history)
    property int serial: 0
    property var jobs: []
    readonly property var zaps: jobs.filter(job => job.lane === "zap").map(job => job.id)
    onOwnerChanged: jobs = []

    function pending(lane, id) {
        return jobs.some(job => job.lane === lane && job.id === id)
    }
    function submit(request, choice) {
        const action = request.action
        const lane = ["react", "undoReaction"].includes(action) ? "reaction"
            : ["repost", "undoRepost"].includes(action) ? "repost" : action
        const limit = {reaction: 64, repost: 32, vote: 8, zap: 32}[lane]
        const id = request.row.id
        const key = lane === "reaction" ? choice : ""
        const queued = jobs.filter(job => job.lane === lane)
        if (!owner || !id || !limit) return false
        if (queued.length >= limit || queued.some(job => job.id === id && job.key === key)) {
            if (lane === "zap") notice(qsTr("Wait for pending zaps to finish."))
            if (lane === "vote") notice(qsTr("Wait for pending votes to finish."))
            return false
        }
        const ticket = String(++serial)
        jobs = jobs.concat([{ticket, lane, id, key, original: request.row.original}])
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
            if (result.error) tasks.notice(result.error)
            else if (result.full) {
                if (job.lane === "vote") tasks.notice(qsTr("Wait for pending votes to finish."))
            } else if (result.sent) {
                if (job.lane === "vote" && result.event?.kind === 1018 && result.event.pubkey === tasks.owner)
                    tasks.voted(result.event)
                tasks.notice(result.sent)
            } else tasks.notice(qsTr("Couldn’t confirm the action."))
        }
    }
    Connections {
        target: backend
        function onQueued(id, saved) {
            const job = tasks.jobs.find(item => item.delivery === id)
            if (!job) return
            tasks.finish(job.ticket)
            if (!saved) tasks.notice(qsTr("Couldn’t save to the delivery queue."))
        }
    }
}
