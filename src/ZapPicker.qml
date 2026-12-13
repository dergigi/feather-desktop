pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: picker
    required property var bridge
    required property string owner
    required property var note
    signal profile(string key)
    readonly property string splitTitle: splits.title
    property var amounts: []
    property bool busy: false
    readonly property string sats: canonical(amount.text)
    readonly property string comment: message.text
    readonly property int characters: comment.replace(/[\uD800-\uDBFF][\uDC00-\uDFFF]/g, "_").length
    readonly property bool secret: /nsec1|ncryptsec1|(?:nostr\+?walletconnect|bunker|nostrconnect):\/\//i.test(comment)
    readonly property bool valid: splits.valid && !!sats && characters <= 280 && !secret && !busy
        && !amount.inputMethodComposing && !message.inputMethodComposing

    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color warning: theme.light ? "#a83838" : "#f1a4a4"
    readonly property var presets: {
        const choices = []
        for (const raw of amounts || []) {
            const value = canonical(String(raw))
            if (value && !choices.includes(value)) choices.push(value)
            if (choices.length === 7) break
        }
        if (!choices.length) return ["21", "42", "69", "210", "420", "2100", "9001"]
        return choices.sort((a, b) => a.length - b.length || (a < b ? -1 : a > b ? 1 : 0))
    }
    readonly property int cells: Math.ceil((presets.length + 2) / 3) * 3
    property bool writing: false
    enabled: !busy
    spacing: 6

    // Reject oversized pasted values intact. Truncating a payment can leave a
    // different amount that looks valid. Keep the entire path in decimal text.
    function canonical(text) {
        if (!/^[0-9]{1,16}$/.test(text)) return ""
        const n = text.replace(/^0+/, "")
        return n.length === 16 && n > "2100000000000000" ? "" : n
    }
    function reset() {
        amount.text = "21"
        message.text = ""
        writing = false
        amount.selectAll()
    }
    function selectAmount(value) {
        amount.text = value
        amount.forceActiveFocus()
        amount.selectAll()
    }
    function writeMessage() {
        writing = true
        message.forceActiveFocus()
    }
    onVisibleChanged: if (visible && !busy) {
        amount.forceActiveFocus()
        amount.selectAll()
    }

    ZapSplitRow {
        id: splits
        Layout.fillWidth: true
        bridge: picker.bridge
        owner: picker.owner
        note: picker.note
        tint: picker.blue
        muted: picker.muted
        onProfile: key => picker.profile(key)
        onReturnToAmount: amount.forceActiveFocus()
    }

    GridLayout {
        Layout.fillWidth: true
        visible: !picker.writing || (picker.Window.window?.height || 0) >= 560
        columns: 3
        columnSpacing: 4
        rowSpacing: 0
        Repeater {
            model: picker.cells
            ToolButton {
                id: choice
                required property int index
                readonly property string value: picker.presets[index] || ""
                readonly property bool custom: index === picker.cells - 2
                readonly property bool compose: index === picker.cells - 1
                readonly property bool selected: !!value && picker.sats === value
                readonly property string shortcut: "Alt+" + (custom ? "A" : compose ? "M" : String(index + 1))
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                Layout.preferredHeight: 48
                enabled: !!value || custom || compose
                opacity: enabled ? 1 : 0
                padding: 4
                Accessible.name: custom ? qsTr("Custom zap amount") : compose ? qsTr("Add public message")
                    : qsTr("%1 sats").arg(value)
                Accessible.ignored: !enabled
                Accessible.selected: selected
                ToolTip.visible: hovered || visualFocus
                ToolTip.text: Accessible.name + "  " + shortcut
                ToolTip.delay: 350
                icon.source: custom ? "qrc:/icons/plus.svg" : compose ? "qrc:/icons/chat.svg" : ""
                icon.color: picker.blue
                background: Rectangle {
                    radius: height / 2
                    color: choice.selected ? (theme.light ? "#d9effc" : "#234258")
                        : choice.hovered ? (theme.light ? "#eef6fa" : "#1d2c37") : "transparent"
                    border.color: picker.blue
                    border.width: choice.visualFocus ? 2 : 0
                }
                Text {
                    anchors.fill: parent
                    anchors.margins: 4
                    text: choice.value.replace(/\B(?=(\d{3})+(?!\d))/g, Qt.locale().groupSeparator)
                    color: picker.blue
                    font.weight: choice.selected ? Font.Bold : Font.Normal
                    font.pixelSize: 15
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 8
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: compose ? picker.writeMessage() : picker.selectAmount(value)
                Shortcut {
                    enabled: picker.visible && choice.enabled
                    sequence: choice.shortcut
                    onActivated: choice.click()
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: amount
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: 48
            inputMethodHints: Qt.ImhDigitsOnly
            selectByMouse: true
            text: "21"
            placeholderText: qsTr("Whole sats")
            Accessible.name: qsTr("Zap amount in sats")
            onAccepted: picker.writeMessage()
            Keys.onDownPressed: picker.writeMessage()
        }
        Label {
            text: amount.text && !picker.sats ? qsTr("Invalid amount") : qsTr("sats")
            color: amount.text && !picker.sats ? picker.warning : picker.muted
        }
        ToolButton {
            visible: picker.writing && !picker.comment
            icon.source: "qrc:/icons/close.svg"
            icon.color: picker.muted
            Accessible.name: qsTr("Close message")
            onClicked: { picker.writing = false; amount.forceActiveFocus() }
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: 84
        visible: picker.writing
        ScrollView {
            anchors.fill: parent
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            TextArea {
                id: message
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                placeholderText: qsTr("Public message")
                Accessible.name: placeholderText
                selectByMouse: true
                activeFocusOnTab: true
                Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus(Qt.TabFocusReason)
                Keys.onBacktabPressed: amount.forceActiveFocus(Qt.BacktabFocusReason)
                rightPadding: 72
            }
        }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            text: picker.secret ? qsTr("Private key") : picker.characters + "/280"
            color: picker.secret || picker.characters > 280 ? picker.warning : picker.muted
            font.pixelSize: 11
        }
    }
}
