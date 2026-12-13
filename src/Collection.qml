pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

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
    signal bookmark(var entry)
    signal visibleKeys(var keys)
    signal bookmarkWindow(string listId, int first)

    readonly property var entries: collection.entries || []
    readonly property int total: collection.total ?? entries.length
    readonly property bool people: !!collection.people
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color wash: theme.light ? "#f0f9ff" : "#172d3a"
    readonly property int rowHeight: people ? 64 : 88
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
        else bookmark(entry)
    }

    // Metadata updates change the labels in place. Request another window
    // only when the visible keys change, not when an avatar arrives.
    readonly property int first: Math.max(0, Math.floor((rows.contentY - rows.originY) / (12 * rowHeight)) * 12 - 4)
    readonly property string windowKeys: expanded && people
        ? entries.slice(first, first + 24).map(entry => entry.key).join(",") : ""
    onFirstChanged: if (expanded && !people) refresh.restart()
    onExpandedChanged: if (expanded) refresh.restart()
    onWindowKeysChanged: refresh.restart()
    Timer {
        id: refresh
        interval: 120
        onTriggered: {
            if (!root.expanded) return
            if (!root.people) root.bookmarkWindow(root.collection.id, root.first)
            else if (root.windowKeys) root.visibleKeys(root.windowKeys.split(","))
        }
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
        readonly property int capacity: root.expanded
            ? Math.max(1, Math.min(7, Math.floor((root.outerHeight - root.covered - rows.y - 160) / root.rowHeight)))
            : root.preview
        height: Math.min(count, capacity) * root.rowHeight
        clip: true
        model: root.expanded ? root.entries.length : Math.min(root.preview, root.entries.length)
        boundsBehavior: Flickable.StopAtBounds
        interactive: count > capacity
        activeFocusOnTab: true
        Keys.onReturnPressed: root.visit(root.entries[currentIndex])
        Keys.onEnterPressed: root.visit(root.entries[currentIndex])
        ScrollBar.vertical: ScrollBar { policy: rows.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        delegate: root.people ? profileRow : bookmarkRow
        Component {
            id: profileRow
            ProfileListRow {
                required property int index
                width: rows.width - (rows.interactive ? 9 : 0)
                height: root.rowHeight
                horizontalPadding: 8
                person: root.entries[index] || ({})
                identityDetails: root.identityDetails
                current: root.expanded && ListView.isCurrentItem
                highlighted: current || (rows.activeFocus && ListView.isCurrentItem)
                readonly property real offset: y - rows.contentY
                readonly property real claimY: root.outerTop + rows.y + offset
                exposed: root.foreground && offset + height > 0 && offset < rows.height
                    && claimY < root.outerHeight && claimY + height > root.covered
                onClicked: {
                    rows.currentIndex = index
                    root.visit(person)
                }
            }
        }
        Component {
            id: bookmarkRow
            ItemDelegate {
                id: item
                required property int index
                readonly property var entry: root.entries[index] || ({})
                readonly property string primary: entry.name || entry.label || ""
                readonly property string detail: entry.browser ? qsTr("Open in browser") : entry.excerpt || (entry.handle ? "@" + entry.handle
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
                    color: "transparent"
                    border.color: root.blue
                    border.width: (root.expanded || rows.activeFocus) && item.ListView.isCurrentItem ? 3 : item.hovered ? 1 : 0
                }
                contentItem: RowLayout {
                    spacing: 12
                    Rectangle {
                        visible: !!item.entry.avatar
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
                        AvatarPicture { url: item.entry.avatar || "" }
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
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: root.muted
                        }
                    }
                    Image {
                        visible: !!item.entry.cover && item.width >= 248
                        source: visible ? backend.imageSource(item.entry.cover) : ""
                        asynchronous: true
                        sourceSize: Qt.size(192, 192)
                        Layout.preferredWidth: 64
                        Layout.preferredHeight: 64
                        clip: true
                        fillMode: Image.PreserveAspectCrop
                        MediaCorners { surround: theme.light ? "#ffffff" : "#10171c" }
                    }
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
