pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Rectangle {
    id: card
    required property var invoice
    required property InvoicePayments payments
    required property string noteId
    required property bool inView
    readonly property color accent: theme.light ? "#176d99" : "#79c4f2"
    readonly property color ink: theme.light ? "#203741" : "#e5edf2"
    readonly property color muted: theme.light ? "#536774" : "#a8bac6"
    readonly property bool connected: !!payments?.online && !!invoice.payable
    readonly property bool interactive: visible && inView && Window.active && !!payments?.available
    readonly property string identity: noteId + "/" + invoice.encoded
    readonly property string status: connected ? payments.records[invoice.hash] || "loading" : "external"
    readonly property bool busy: payments?.job?.paymentHash === invoice.hash
    readonly property bool reviewing: payments?.reviewer === card
    readonly property bool armed: reviewing && !!payments.token
    readonly property bool canConfirm: armed && !guard.running && !expired && interactive
    property bool expired: true
    readonly property string amount: {
        if (!invoice.msats) return qsTr("Lightning invoice")
        // Keep sub-satoshi digits exact even above JS's safe integer range.
        const digits = invoice.msats.padStart(4, "0")
        const whole = Number(digits.slice(0, -3)).toLocaleString(Qt.locale(), "f", 0)
        const fraction = digits.slice(-3).replace(/0+$/, "")
        return qsTr("%1 sats").arg(whole + (fraction ? Qt.locale().decimalPoint + fraction : ""))
    }
    readonly property string subtitle: {
        if (status === "paid") return qsTr("Paid")
        if (status === "uncertain") return qsTr("Payment unconfirmed")
        if (status === "unavailable") return qsTr("Payment history unavailable")
        const time = Qt.formatDateTime(new Date(invoice.expiresMillis), "d MMM yyyy, HH:mm")
        return (expired ? qsTr("Expired %1") : qsTr("Expires %1")).arg(time)
    }

    function refresh() {
        const remaining = invoice.expiresMillis - Date.now()
        expired = !(remaining > 0)
        if (expired && reviewing) payments.cancel()
        expiry.stop()
        if (!expired) {
            expiry.interval = Math.min(remaining, 60000)
            expiry.start()
        }
        if (connected) payments.inspect(invoice)
    }
    Timer { id: expiry; onTriggered: card.refresh() }
    Timer { id: guard; interval: 500 }
    onArmedChanged: if (armed) guard.restart()
    onInteractiveChanged: {
        if (!interactive && reviewing) payments.cancel()
        if (interactive) Qt.callLater(refresh)
    }
    onIdentityChanged: {
        if (reviewing) payments.cancel()
        Qt.callLater(refresh)
    }
    onStatusChanged: if (status === "loading") Qt.callLater(refresh)
    Component.onCompleted: refresh()
    Component.onDestruction: if (payments?.reviewer === card) payments.cancel()

    radius: 14
    color: theme.light ? "#edf5fa" : "#1b2932"
    readonly property int inset: 12
    readonly property bool wrap: Math.max(amountLabel.implicitWidth, expiryLabel.implicitWidth) + controls.width + 3 * inset > width
    implicitHeight: details.y + details.height + (wrap && controls.width ? controls.height + 5 : 0) + 10
    Column {
        id: details
        x: card.inset
        y: 10
        width: Math.max(1, card.width - 2 * x)
        spacing: 3
        Text {
            id: amountLabel
            width: parent.width
            text: card.amount
            wrapMode: Text.Wrap
            color: card.expired && card.status !== "paid" ? card.muted : card.ink
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Text {
            id: expiryLabel
            width: parent.width
            text: card.subtitle
            wrapMode: Text.Wrap
            color: card.status === "paid" ? card.accent : card.muted
            font.pixelSize: 12
        }
    }

    component Action: AbstractButton {
        id: button
        implicitWidth: Math.max(36, label.implicitWidth + 20)
        implicitHeight: 36
        focusPolicy: Qt.StrongFocus
        autoRepeat: false
        property bool primary: false
        background: Rectangle {
            radius: height / 2
            color: button.primary ? card.accent : Qt.alpha(card.accent, button.hovered ? 0.23 : 0.12)
            border.width: button.visualFocus ? 2 : 0
            border.color: card.ink
        }
        contentItem: Text {
            id: label
            text: button.text
            color: button.primary ? card.color : card.accent
            font.weight: Font.DemiBold
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        // Keep activation local to a focused control, including key repeats.
        function activation(event) {
            return !event.modifiers && [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key)
        }
        Keys.onShortcutOverride: event => { if (activation(event)) event.accepted = true }
        Keys.onPressed: event => {
            if (!activation(event)) return
            event.accepted = true
            if (!event.isAutoRepeat) button.click()
        }
        Keys.onReleased: event => { if (activation(event)) event.accepted = true }
    }
    Row {
        id: controls
        spacing: 6
        x: card.width - width - card.inset
        y: card.wrap ? details.y + details.height + 5 : (card.height - height) / 2
        BusyIndicator {
            width: 36; height: 36
            visible: card.busy || card.status === "loading"
            running: visible
            Accessible.name: qsTr("Checking invoice")
        }
        Action {
            visible: !card.busy && !card.expired && ["external", "ready"].includes(card.status)
            enabled: card.interactive && !card.payments.job
            Accessible.name: card.armed ? qsTr("Cancel payment") : qsTr("Open invoice in Lightning wallet")
            ToolTip.visible: hovered
            ToolTip.text: Accessible.name
            implicitWidth: 36
            contentItem: ControlsImpl.IconImage {
                source: card.armed ? "icons/close.svg" : "icons/external.svg"
                color: card.accent
                sourceSize: Qt.size(18, 18)
                fillMode: Image.Pad
            }
            onClicked: {
                if (card.armed) { card.payments.cancel(); return }
                if (!card.interactive || Date.now() >= card.invoice.expiresMillis) return
                if (!Qt.openUrlExternally("lightning:" + card.invoice.encoded))
                    card.payments.warning(qsTr("No Lightning wallet found."))
            }
        }
        Action {
            visible: (!card.busy || card.reviewing) && card.status === "ready" && !card.expired
            enabled: card.interactive && (!card.payments.job || card.reviewing)
            text: card.armed ? qsTr("Confirm") : qsTr("Pay")
            primary: card.armed
            Accessible.name: (card.armed ? qsTr("Confirm payment of %1") : qsTr("Pay %1")).arg(card.amount)
            onClicked: card.payments.start(card, card.armed ? "payInvoice" : "reviewInvoice")
        }
        Action {
            visible: !card.busy && card.status === "uncertain"
            enabled: card.interactive && !card.payments.job
            text: qsTr("Check status")
            Accessible.name: qsTr("Check payment status for %1").arg(card.amount)
            onClicked: card.payments.start(card, "checkInvoice")
        }
    }
}
