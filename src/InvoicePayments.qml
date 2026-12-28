pragma ComponentBehavior: Bound
import QtQuick

// One controller per session. A payment outlives its delegate, but the
// confirmation belongs to one particular rendering of the signed note.
Item {
    id: payments
    required property var bridge
    required property string owner
    required property bool connected
    required property bool available
    signal warning(string message)
    readonly property bool online: !!owner && connected && !!bridge && !bridge.preview
    property int serial: 0
    property var records: ({})
    property var lookups: new Map()
    property var job: null
    property var reviewer: null
    property string token: ""
    property double deadline: 0
    readonly property bool paying: !!job && job.action !== "reviewInvoice"

    function reset() {
        cancel()
        job = null
        lookups.clear()
        records = ({})
    }
    onOwnerChanged: reset()
    onConnectedChanged: reset()
    onAvailableChanged: if (!available) cancel()
    function cancel() {
        reviewer = null
        token = ""
        deadline = 0
        timeout.stop()
    }
    Timer { id: timeout; onTriggered: payments.cancel() }

    function request(action, invoice) {
        return {action, owner, ticket: "invoice-" + (++serial), invoice: invoice.encoded,
                paymentHash: invoice.hash, msats: invoice.msats}
    }
    function inspect(invoice) {
        // This action reads the local journal only. A network lookup always
        // requires an explicit Check status.
        if (!online || !invoice?.msats || records[invoice.hash] || lookups.has(invoice.hash)) return
        const msg = request("invoiceStatus", invoice)
        lookups.set(invoice.hash, msg.ticket)
        bridge.send(msg)
    }
    function record(hash, state) {
        const updated = Object.assign({}, records)
        updated[hash] = state
        records = updated
    }
    function start(card, action) {
        if (!online || !available || job || !card.interactive) return
        const invoice = card.invoice
        const state = records[invoice.hash]
        const msg = request(action, invoice)
        if (action === "checkInvoice") {
            if (state !== "uncertain") return
        } else {
            if (state !== "ready" || Date.now() >= invoice.expiresMillis) return
            if (action === "payInvoice") {
                if (card !== reviewer || !token || Date.now() >= deadline || !card.canConfirm) return
                msg.token = token
            } else if (action !== "reviewInvoice") return
        }
        cancel()
        if (action === "reviewInvoice") reviewer = card
        job = msg
        bridge.send(msg)
    }
    Connections {
        target: payments.bridge
        ignoreUnknownSignals: true
        function onResult(data) {
            const result = data.invoiceResult
            if (!result || !payments.online || result.owner !== payments.owner) return
            const hash = result.paymentHash
            if (payments.lookups.get(hash) === result.ticket && result.ticket) {
                payments.lookups.delete(hash)
                payments.record(hash, ["paid", "uncertain", "ready"].includes(result.state)
                    ? result.state : "unavailable")
                return
            }
            const pending = payments.job
            if (!pending || pending.ticket !== result.ticket || pending.paymentHash !== hash) return
            payments.job = null
            if (result.state === "confirm" && pending.action === "reviewInvoice") {
                const remaining = Math.min(10000, result.expiresAtMs - Date.now())
                if (payments.reviewer?.interactive && remaining > 500 && result.token) {
                    payments.deadline = Date.now() + remaining
                    payments.token = result.token
                    timeout.interval = Math.floor(remaining)
                    timeout.restart()
                } else payments.cancel()
                return
            }
            payments.cancel()
            const uncertain = pending.action === "checkInvoice" || (pending.action === "payInvoice" && result.state !== "failed")
            const state = ["paid", "uncertain", "ready"].includes(result.state)
                ? result.state : uncertain ? "uncertain" : "ready"
            payments.record(hash, state)
            if (result.error) payments.warning(result.error)
        }
    }
}
