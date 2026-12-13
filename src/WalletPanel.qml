pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property var pendingZaps
    required property var history
    required property var details
    required property bool busy
    signal check(string hash)
    spacing: 6
    Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        text: panel.details.name || qsTr("Nostr Wallet Connect")
        elide: Text.ElideRight
        opacity: 0.75
    }
    Label {
        Layout.fillWidth: true
        text: panel.details.balanceSats != null ? qsTr("%1 sats").arg(panel.details.balanceSats)
            : panel.details.balanceSats === null ? qsTr("Balance unavailable") : qsTr("Refresh to check your balance.")
        font.pixelSize: panel.details.balanceSats != null ? 25 : 14
    }
    Label {
        Layout.fillWidth: true
        visible: !!panel.history.unavailable
        wrapMode: Text.Wrap
        text: qsTr("Can't read the local payment history. Zaps are paused.")
    }
    Label {
        Layout.fillWidth: true
        visible: panel.pendingZaps.length > 0
        text: panel.pendingZaps.length === 1 ? qsTr("One zap in progress")
            : qsTr("%1 zaps in progress").arg(panel.pendingZaps.length)
    }
    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 148)
        visible: count > 0
        clip: true
        model: panel.history.pending || []
        ScrollBar.vertical: ScrollBar {}
        delegate: RowLayout {
            required property var modelData
            width: ListView.view.width
            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: qsTr("%1 sats unconfirmed").arg(parent.modelData.sats) + " · " + parent.modelData.hash.slice(0, 10)
            }
            Button {
                text: qsTr("Check")
                enabled: !panel.busy && !panel.pendingZaps.includes(parent.modelData.note)
                onClicked: panel.check(parent.modelData.hash)
            }
        }
    }
}
