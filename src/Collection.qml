pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

Column {
    id: root
    required property IdentityDetails identityDetails
    required property var collection
    required property bool expanded
    required property bool foreground
    required property real outerTop
    required property real outerHeight
    required property real covered
    signal profile(string key)
    signal thread(string id)
    signal address(string value)
    signal visibleKeys(var keys)

    readonly property var entries: collection.entries || []
    readonly property int total: collection.total ?? entries.length
    readonly property bool people: !!collection.people
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color wash: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property int rowHeight: people ? 60 : 88
    readonly property int preview: 3
    spacing: 6

    function stepEntry(step) {
        rows.currentIndex = Math.max(0, Math.min(rows.count - 1, rows.currentIndex + step))
        rows.positionViewAtIndex(rows.currentIndex, ListView.Contain)
    }
    function openCurrent() { visit(entries[rows.currentIndex]) }
    function visit(entry) {
        if (!entry || !entry.key) return
        if (entry.type === "profile") profile(entry.key)
        else if (entry.type === "address") address(entry.key)
        else if (entry.type === "thread") thread(entry.key)
    }

    // Metadata updates change the labels in place. Request another window
    // only when the visible keys change, not when an avatar arrives.
    readonly property string windowKeys: {
        if (!expanded || !people) return ""
        const index = Math.max(0, Math.floor((rows.contentY - rows.originY) / rowHeight))
        const first = Math.max(0, Math.floor(index / 12) * 12 - 4)
        return entries.slice(first, first + 24).map(entry => entry.key).join(",")
    }
    onWindowKeysChanged: refresh.restart()
    Timer {
        id: refresh
        interval: 120
        onTriggered: if (root.expanded && root.windowKeys) root.visibleKeys(root.windowKeys.split(","))
    }
    Text {
        visible: text.length > 0
        width: root.width
        text: root.collection.title || ""
        textFormat: Text.PlainText
        color: root.ink
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }

    ListView {
        id: rows
        width: root.width
        height: Math.min(count, 7) * root.rowHeight
        clip: true
        model: root.expanded ? root.entries.length : Math.min(root.preview, root.entries.length)
        boundsBehavior: Flickable.StopAtBounds
        interactive: count > 7
        activeFocusOnTab: true
        Keys.onReturnPressed: root.visit(root.entries[currentIndex])
        Keys.onEnterPressed: root.visit(root.entries[currentIndex])
        ScrollBar.vertical: ScrollBar { policy: rows.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        readonly property var selectedRow: currentItem
        Shortcut {
            sequence: "Alt+I"
            enabled: root.expanded && root.foreground && !!rows.selectedRow?.identity?.visible && rows.selectedRow.identity.exposed
            onActivated: rows.selectedRow.identity.click()
        }
        delegate: ItemDelegate {
            readonly property IdentityBadge identity: claimBadge
            id: item
            required property int index
            readonly property var entry: root.entries[index] || ({})
            readonly property string primary: entry.name || entry.label || ""
            readonly property string detail: claimBadge.label || entry.excerpt || (entry.handle ? "@" + entry.handle
                : entry.name && entry.name !== entry.label ? entry.label : "") || ""
            width: rows.width - (rows.interactive ? 9 : 0)
            height: root.rowHeight
            padding: 8
            focusPolicy: Qt.NoFocus
            Accessible.name: primary + (detail ? " " + detail : "")
            onClicked: {
                rows.currentIndex = index
                root.visit(entry)
            }
            background: Rectangle {
                radius: 12
                color: root.blue
                opacity: (root.expanded || rows.activeFocus) && item.ListView.isCurrentItem ? 0.16 : item.hovered ? 0.1 : 0
            }
            contentItem: RowLayout {
                spacing: 12
                Rectangle {
                    visible: root.people || !!item.entry.avatar
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    radius: 20
                    color: root.wash
                    Text {
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: item.primary.slice(0, 1).toUpperCase()
                        color: root.blue
                        font.pixelSize: 17
                    }
                    Image {
                        anchors.fill: parent
                        source: item.entry.avatar ? backend.imageSource(item.entry.avatar) : ""
                        asynchronous: true
                        sourceSize: Qt.size(96, 96)
                        fillMode: Image.PreserveAspectCrop
                        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && status === Image.Ready
                        layer.effect: MultiEffect {
                            maskEnabled: true
                            maskSource: mask
                            maskThresholdMin: 0.5
                            maskSpreadAtMin: 1
                        }
                    }
                    Rectangle { id: mask; anchors.fill: parent; radius: 20; visible: false; layer.enabled: true }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        Layout.fillWidth: true
                        text: item.primary
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        color: root.ink
                    }
                    Text {
                        visible: text.length > 0
                        Layout.fillWidth: true
                        text: item.detail
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: root.people ? 1 : 2
                        elide: Text.ElideRight
                        color: root.muted
                    }
                }
                IdentityBadge {
                    id: claimBadge
                    compact: true
                    details: root.identityDetails
                    claim: root.people ? item.entry.nip05 || "" : ""
                    author: item.entry.key || ""
                    readonly property real offset: item.y - rows.contentY
                    readonly property real claimY: root.outerTop + rows.y + offset
                    exposed: root.foreground && offset + item.height > 0 && offset < rows.height
                        && claimY < root.outerHeight && claimY + item.height > root.covered
                }
                ToolButton {
                    visible: root.people
                    readonly property bool following: (backend.profile.following || []).includes(item.entry.key)
                    icon.source: following ? "qrc:/icons/person-check.svg" : "qrc:/icons/person.svg"
                    icon.width: 20
                    icon.height: 20
                    icon.color: following ? root.blue : root.muted
                    focusPolicy: Qt.NoFocus
                    Accessible.name: following ? qsTr("Following") : qsTr("Not following")
                    onClicked: root.visit(item.entry)
                }
            }
        }
    }

    ToolButton {
        visible: !root.expanded && root.total > rows.count
        text: root.people ? qsTr("View all %1 people").arg(root.total)
                          : qsTr("View all %1 bookmarks").arg(root.total)
        onClicked: root.thread(root.collection.id)
    }
}
