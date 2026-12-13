pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property var pendingZaps
    required property var history
    required property bool busy
    required property bool quickZaps
    required property bool changing
    signal changeQuickZaps(bool enabled)
    signal check(string hash)
    spacing: 6
    required property var bridge
    required property string owner
    signal updated(var history)
    signal remove()
    property int serial: 0
    property int ticket: 0
    property string aliasName: ""
    property string balance: ""
    readonly property string activeOwner: !busy && !pendingZaps.length ? owner : ""
    readonly property color tint: theme.light ? "#2479a9" : "#79c4f2"

    function stop() {
        if (ticket) {
            ticket = 0
            bridge.send({action: "stopWalletInfo"})
        }
    }
    function refresh() {
        if (!activeOwner || !bridge || ticket || bridge.preview) return
        balance = ""
        ticket = ++serial
        bridge.send({action: "walletInfo", owner: activeOwner, ticket})
    }
    onActiveOwnerChanged: {
        stop()
        aliasName = ""
        balance = ""
        if (activeOwner) refresh()
    }
    Connections {
        target: panel.bridge
        function onResult(data) {
            const info = data.walletInfo
            if (!info || !panel.ticket || info.ticket !== panel.ticket || info.owner !== panel.activeOwner) return
            if (info.history) panel.updated(info.history)
            if (info.name !== undefined) panel.aliasName = info.name
            if (info.balanceSats != null) panel.balance = info.balanceSats
            if (info.done) panel.ticket = 0
        }
    }
    Shortcut {
        sequence: "Ctrl+R"
        enabled: panel.visible && !!panel.activeOwner && !panel.ticket
        onActivated: panel.refresh()
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            textFormat: Text.PlainText
            text: panel.aliasName || qsTr("Wallet connected")
            elide: Text.ElideRight
            font.pixelSize: 16
            font.weight: Font.Medium
        }
        Label {
            visible: !!panel.balance
            Layout.maximumWidth: panel.width * 0.55
            // The bridge keeps exact decimal strings even above 2^53.
            text: qsTr("%1 sats").arg(panel.balance.replace(/\B(?=(\d{3})+(?!\d))/g, Qt.locale().groupSeparator))
            font.pixelSize: 15
            font.weight: Font.Medium
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 9
            maximumLineCount: 1
        }
        Item {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            BusyIndicator {
                anchors.centerIn: parent
                width: 28
                height: width
                running: !!panel.ticket
                Accessible.name: qsTr("Checking wallet…")
            }
            ToolButton {
                anchors.fill: parent
                visible: !panel.ticket
                enabled: !!panel.activeOwner
                opacity: enabled ? 1 : 0.38
                icon.source: "qrc:/icons/sync.svg"
                icon.color: panel.tint
                Accessible.name: qsTr("Refresh wallet")
                ToolTip.visible: hovered || visualFocus
                ToolTip.text: Accessible.name + " (Ctrl+R)"
                onClicked: panel.refresh()
            }
        }
        ToolButton {
            enabled: !!panel.activeOwner
            opacity: enabled ? 1 : 0.38
            icon.source: "qrc:/icons/trash.svg"
            icon.color: panel.tint
            Accessible.name: qsTr("Disconnect wallet")
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: Accessible.name
            onClicked: panel.remove()
        }
    }
    CheckBox {
        Layout.fillWidth: true
        text: qsTr("Quick zaps for this session")
        Accessible.description: qsTr("When enabled, Z or a click on the bolt sends 21 sats without a review. Right-click the bolt or press Ctrl+Shift+Z to choose an amount.")
        ToolTip.text: Accessible.description
        ToolTip.visible: hovered || visualFocus
        enabled: !!panel.activeOwner && !panel.changing && (!panel.history.unavailable || panel.quickZaps)
        checked: panel.quickZaps
        nextCheckState: () => panel.quickZaps ? Qt.Checked : Qt.Unchecked
        onClicked: panel.changeQuickZaps(!panel.quickZaps)
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("21 sats per zap without confirmation")
        color: panel.quickZaps ? panel.tint : theme.light ? "#536774" : "#abbecb"
        font.pixelSize: 13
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
