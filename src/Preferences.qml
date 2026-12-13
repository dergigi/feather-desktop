pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: sheet
    required property AccountSettings state
    required property bool carousel
    required property bool linkPreviews
    signal previewsChange(bool enabled)
    signal layoutChange(bool enabled)
    signal wallet()
    signal logout()
    signal profile(string key)
    signal openLists(string tab)
    signal unlock(var event)
    signal feather()
    signal tracker()
    signal composeIssue(bool feature)
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property string project: "https://github.com/dergigi/feather-desktop"
    readonly property var person: backend.profile.self || ({})
    property bool clearing: false
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(464, parent ? parent.width - 24 : 464)
    height: Math.min(column.implicitHeight + 40, parent ? parent.height - 24 : 600)
    padding: 20
    modal: true
    focus: true
    Overlay.modal: Rectangle { color: "#85000000" }
    Material.accent: blue
    background: Rectangle { radius: 24; color: theme.light ? "#f5fafd" : "#18232b" }
    onOpened: {
        clearing = false
        scroll.ScrollBar.vertical.position = 0
        mediaStorage.refresh()
        state.refresh(true)
        state.refreshServers()
    }
    component ActionIcon: ToolButton {
        id: action
        required property string glyph
        required property string label
        readonly property bool moderation: glyph === "muted-person"
        implicitWidth: 42
        implicitHeight: 42
        Accessible.name: label
        ToolTip.text: label
        ToolTip.visible: hovered || visualFocus
        icon.source: glyph === "feather" ? "qrc:/feather-desktop.svg" : "qrc:/icons/" + glyph + ".svg"
        icon.width: 22
        icon.height: 22
        icon.color: glyph === "feather" ? "transparent" : moderation ? (theme.light ? "#a83838" : "#f1a4a4") : sheet.blue
        background: Rectangle {
            radius: height / 2
            color: action.moderation ? (theme.light ? "#ffdad6" : "#54282a") : theme.light ? "#dceffb" : "#233e51"
            opacity: action.hovered || action.visualFocus ? 1 : 0.72
            border.color: action.moderation ? action.icon.color : sheet.blue
            border.width: action.visualFocus ? 2 : 0
        }
    }
    component Toggle: RowLayout {
        id: line
        required property string glyph
        required property string label
        property string accessibleLabel: label
        required property bool selected
        signal change(bool value)
        Layout.fillWidth: true
        spacing: 12
        ToolButton {
            icon.source: "qrc:/icons/" + line.glyph + ".svg"
            icon.color: sheet.blue
            focusPolicy: Qt.NoFocus
            Accessible.ignored: true
            onClicked: line.change(!line.selected)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: line.label
            TapHandler { onTapped: line.change(!line.selected) }
        }
        Switch {
            Accessible.name: line.accessibleLabel
            checked: line.selected
            onToggled: line.change(checked)
        }
    }

    contentItem: ScrollView {
        id: scroll
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            id: column
            width: scroll.availableWidth - Math.max(8, scroll.ScrollBar.vertical.width)
            spacing: 9
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: backend.loggedIn
                Avatar {
                    person: sheet.person
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    TapHandler { onTapped: { sheet.close(); sheet.profile(sheet.state.owner) } }
                }
                Button {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    id: profileButton
                    text: sheet.person.name || sheet.state.owner.slice(0, 12) + "…"
                    flat: true
                    font.pixelSize: 17
                    font.capitalization: Font.MixedCase
                    Accessible.name: qsTr("Open profile")
                    contentItem: Label {
                        text: profileButton.text
                        font: profileButton.font
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: { sheet.close(); sheet.profile(sheet.state.owner) }
                }
                ActionIcon { glyph: "wallet"; label: qsTr("Wallet"); onClicked: { sheet.close(); sheet.wallet() } }
                ActionIcon { glyph: "logout"; label: qsTr("Log out"); onClicked: { sheet.close(); sheet.logout() } }
            }
            Rectangle { visible: backend.loggedIn; Layout.fillWidth: true; implicitHeight: 1; color: sheet.muted; opacity: 0.22 }
            Toggle {
                visible: backend.loggedIn
                glyph: "sensitive-content"
                label: qsTr("Show NSFW")
                accessibleLabel: qsTr("Show sensitive content")
                selected: backend.sensitive
                onChange: value => sheet.state.edit({showSensitive: value})
            }
            Toggle {
                visible: backend.loggedIn
                glyph: "proof-of-work"
                label: "PoW"
                accessibleLabel: qsTr("Proof of work")
                selected: sheet.state.proofOfWork
                onChange: value => sheet.state.edit({proofOfWork: value})
            }
            Toggle {
                glyph: "photo-carousel"
                label: qsTr("Photo carousel")
                selected: sheet.carousel
                onChange: value => sheet.layoutChange(value)
            }
            Toggle {
                visible: backend.loggedIn
                glyph: "upload"
                label: qsTr("Auto-upload media to Blossom (public)")
                selected: backend.uploadOnPick
                onChange: value => backend.uploadOnPick = value
            }
            RowLayout {
                visible: backend.loggedIn && sheet.state.uploadServers.length > 1
                Layout.fillWidth: true
                spacing: 12
                ToolButton {
                    icon.source: "qrc:/icons/storage.svg"
                    icon.color: sheet.blue
                    focusPolicy: Qt.NoFocus
                    Accessible.ignored: true
                    onClicked: serverChoice.popup.open()
                }
                ComboBox {
                    id: serverChoice
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    flat: true
                    Accessible.name: qsTr("Preferred upload server")
                    model: [qsTr("Use profile order")].concat(sheet.state.uploadServers.map(url => url.slice(8)))
                    currentIndex: sheet.state.uploadServers.indexOf(sheet.state.preferredServer) + 1
                    onActivated: index => sheet.state.prefer(index ? sheet.state.uploadServers[index - 1] : "")
                    background: Rectangle {
                        radius: 8
                        color: serverChoice.hovered || serverChoice.visualFocus ? Qt.alpha(sheet.blue, 0.1) : "transparent"
                        border.color: sheet.blue
                        border.width: serverChoice.visualFocus ? 1 : 0
                    }
                    popup.background: Rectangle {
                        radius: 12
                        color: theme.light ? "#ffffff" : "#233441"
                    }
                    contentItem: Item {
                        implicitHeight: 44
                        Column {
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Label { text: serverChoice.Accessible.name; width: parent.width; elide: Text.ElideRight }
                            Label {
                                width: parent.width
                                text: serverChoice.currentText
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                color: sheet.muted
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }
            RowLayout {
                visible: backend.loggedIn
                Layout.fillWidth: true
                spacing: 12
                ActionIcon {
                    glyph: "hourglass"
                    label: deliveryLabel.text
                    onClicked: deliveryChoice.popup.open()
                }
                Label {
                    id: deliveryLabel
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Delivery after quit")
                    TapHandler { onTapped: deliveryChoice.popup.open() }
                }
                ComboBox {
                    id: deliveryChoice
                    Accessible.name: deliveryLabel.text
                    model: [qsTr("Off"), qsTr("2 minutes"), qsTr("Until sent")]
                    currentIndex: Math.min(2, backend.deliveryMode)
                    onActivated: index => { if (index !== 2 || backend.deliveryMode !== 3) backend.deliveryMode = index }
                    implicitContentWidthPolicy: ComboBox.WidestText
                }
            }
            Toggle {
                visible: Qt.platform.os === "linux" && backend.loggedIn && backend.deliveryMode >= 2
                glyph: "sync"
                label: qsTr("Resume delivery at desktop login")
                selected: backend.deliveryMode === 3
                onChange: value => backend.deliveryMode = value ? 3 : 2
            }
            Toggle {
                glyph: "link"
                label: qsTr("Load link and podcast previews")
                selected: sheet.linkPreviews
                onChange: value => sheet.previewsChange(value)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ActionIcon {
                    glyph: "storage"
                    label: qsTr("Clear cached media")
                    onClicked: sheet.clearing = !sheet.clearing
                }
                Label {
                    Layout.fillWidth: true
                    text: budget.usedText
                    Accessible.name: qsTr("%1 cached").arg(text)
                    color: budget.usageColor
                }
                Label { text: budget.limitText; font.pixelSize: 16 }
            }
            CacheBudgetSlider {
                id: budget
                Layout.fillWidth: true
                accent: sheet.blue
                muted: sheet.muted
            }
            Button {
                visible: sheet.clearing
                text: qsTr("Clear cached media for all accounts")
                enabled: !!mediaStorage && !mediaStorage.busy
                onClicked: { sheet.clearing = false; mediaStorage.clear() }
            }
            Label { visible: !!text; Layout.fillWidth: true; wrapMode: Text.Wrap; text: mediaStorage?.error || ""; textFormat: Text.PlainText }
            RowLayout {
                visible: backend.loggedIn
                Layout.fillWidth: true
                spacing: 10
                ActionIcon { glyph: "person-check"; label: qsTr("Following"); onClicked: { sheet.close(); sheet.openLists("following") } }
                ActionIcon { glyph: "hashtag"; label: qsTr("Hashtags"); onClicked: { sheet.close(); sheet.openLists("hashtags") } }
                ActionIcon { glyph: "muted-word"; label: qsTr("Muted words"); onClicked: { sheet.close(); sheet.openLists("words") } }
                ActionIcon { glyph: "muted-person"; label: qsTr("Muted accounts"); onClicked: { sheet.close(); sheet.openLists("muted") } }
                Item { Layout.fillWidth: true }
                ActionIcon {
                    glyph: "sync"
                    label: qsTr("Sync encrypted settings")
                    visible: !sheet.state.syncing
                    onClicked: sheet.state.refresh(true)
                }
                BusyIndicator {
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 42
                    running: sheet.state.syncing
                    visible: running
                    Accessible.name: qsTr("Syncing settings with your signer…")
                }
            }
            Label {
                Layout.fillWidth: true
                text: sheet.state.syncing ? "" : sheet.state.warning
                textFormat: Text.PlainText
                visible: backend.loggedIn && !!text
                wrapMode: Text.Wrap
                color: sheet.muted
            }
            Repeater {
                model: backend.profile.locked || []
                delegate: Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.kind === 10015 ? qsTr("Unlock private hashtags") : qsTr("Unlock private mutes")
                    onClicked: { sheet.close(); sheet.unlock(modelData) }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: sheet.muted; opacity: 0.22 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                ActionIcon {
                    visible: backend.loggedIn
                    glyph: "bug-report"
                    label: qsTr("Report a bug")
                    onClicked: { sheet.close(); sheet.composeIssue(false) }
                }
                ActionIcon {
                    visible: backend.loggedIn
                    glyph: "feature-request"
                    label: qsTr("Suggest a feature")
                    onClicked: { sheet.close(); sheet.composeIssue(true) }
                }
                Item { Layout.fillWidth: true }
                ActionIcon { glyph: "birdhouse"; label: qsTr("Feather homepage"); onClicked: Qt.openUrlExternally("https://feather.dergigi.com") }
                ActionIcon { visible: backend.loggedIn; glyph: "feather"; label: qsTr("Feather profile"); onClicked: { sheet.close(); sheet.feather() } }
            }
            RowLayout {
                Layout.fillWidth: true
                ActionIcon {
                    visible: backend.loggedIn
                    glyph: "project-code"
                    label: qsTr("Repository issues")
                    onClicked: { sheet.close(); sheet.tracker() }
                }
                Item { Layout.fillWidth: true }
                Button {
                    text: "v" + Qt.application.version
                    font.capitalization: Font.MixedCase
                    flat: true
                    onClicked: Qt.openUrlExternally(sheet.project + "/tree/" + text)
                }
            }
        }
    }
}
