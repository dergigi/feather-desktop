pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

Item {
    id: guide
    required property color ink
    required property color muted
    required property color accent
    signal dismiss()
    readonly property bool wide: width >= 640
    readonly property int inset: wide ? 24 : 16
    readonly property color rule: Qt.alpha(ink, 0.1)
    // Each row describes one action. A pipe separates equivalent keys.
    readonly property var groups: [
        [qsTr("Navigation"), [
            ["J|↓", qsTr("Next note")],
            ["K|↑", qsTr("Previous note")],
            ["Enter|L|→", qsTr("Open thread")],
            ["Esc|H|←|⌫", qsTr("Back")],
            ["Alt+F", qsTr("Expand or restore column")],
            ["Ctrl+←", qsTr("Previous column")],
            ["Ctrl+→", qsTr("Next column")],
            ["Space", qsTr("Play or pause video, open photo or page down")],
            ["PgDown", qsTr("Page down")],
            ["Shift+Space|PgUp", qsTr("Page up")],
            ["G", qsTr("First note")],
            ["Shift+G", qsTr("Last note")],
            ["Home", qsTr("Return to Posts")],
            ["Shift+Home", qsTr("Return to the opening post")],
            ["Ctrl+R", qsTr("Refresh")],
            ["Ctrl+,", qsTr("Settings")],
            ["?", qsTr("Keyboard shortcuts")],
            ["Q", qsTr("Quit")],
        ]],
        [qsTr("Feeds"), [
            ["]", qsTr("Next feed")],
            ["[", qsTr("Previous feed")],
            ["Ctrl+Tab", qsTr("Next tab")],
            ["Ctrl+Shift+Tab", qsTr("Previous tab")],
            ["/|Ctrl+F", qsTr("Search profiles")],
            ["Ctrl+Shift+F", qsTr("Search cached notes")],
            ["1", qsTr("Posts")],
            ["2", qsTr("Photos")],
            ["3", qsTr("Notifications")],
            ["4", qsTr("Saved")],
            ["5", qsTr("Videos")],
            ["6", qsTr("Articles")],
            ["7", qsTr("Highlights")],
            ["8", qsTr("Polls")],
            ["9", qsTr("Voice")],
            ["0", qsTr("Hashtags")],
            ["Ctrl+1", qsTr("Reactions")],
            ["Ctrl+2", qsTr("Podcasts")],
            ["Ctrl+3", qsTr("Public bookmarks")],
            ["Ctrl+4", qsTr("People")],
            ["Ctrl+5", qsTr("Apps")],
            ["Ctrl+6", qsTr("Emoji packs")],
            ["Ctrl+7", qsTr("Zap activity")],
            ["Ctrl+8", qsTr("Attestations")],
            ["Ctrl+9", qsTr("Recipes")],
            ["Ctrl+0", qsTr("Projects")],
        ]],
        [qsTr("Reading"), [
            ["F", qsTr("Open video, photos or first link")],
            ["X", qsTr("Expand or collapse note")],
            ["O", qsTr("Open first quote or attested note")],
            ["Shift+O", qsTr("Choose a quoted post")],
            ["Alt+↑", qsTr("Open parent post or web page")],
            [".", qsTr("Load earlier posts or more replies")],
            ["Enter", qsTr("Toggle cached text of a deleted post")],
            ["Ctrl+T", qsTr("Translate note or selection offline")],
            ["Alt+D", qsTr("Reader status and connection details")],
            ["Shift+T", qsTr("Cycle timestamp format")],
            ["B", qsTr("Toggle local bookmark")],
            ["P", qsTr("Open author’s profile")],
            ["Shift+P", qsTr("See who reposted")],
            ["Shift+H", qsTr("See matching hashtags")],
            ["Shift+Enter", qsTr("Open the original list")],
            ["O", qsTr("Open highlight source")],
            ["Alt+P", qsTr("Open original author of a highlight")],
            ["Alt+1–9", qsTr("Choose poll options")],
            ["Alt+Enter", qsTr("Vote")],
            ["Alt+V", qsTr("See voters")],
        ]],
        [qsTr("Writing"), [
            ["N", qsTr("New note")],
            ["R", qsTr("Reply")],
            ["Shift+Q", qsTr("Quote post")],
            ["Ctrl+N", qsTr("Open regular note draft")],
            ["Ctrl+Shift+N", qsTr("Reopen draft")],
            ["Ctrl+W", qsTr("Close draft")],
            ["Ctrl+Enter", qsTr("Send draft")],
            ["Ctrl+O", qsTr("Attach photos or video")],
            ["Ctrl+V", qsTr("Paste a Nostr link, image or files")],
            ["Ctrl+U", qsTr("Upload attachments")],
            ["Ctrl+G", qsTr("Add a GIF")],
            ["Ctrl+M", qsTr("Preview attachments")],
            ["←|→", qsTr("Select a thumbnail in the attachment strip")],
            ["Enter", qsTr("Preview selected attachment")],
            ["Y", qsTr("Copy uploaded link in preview")],
            ["←|→", qsTr("Change attachment in preview")],
            ["Delete", qsTr("Remove attachment in preview")],
            ["Space", qsTr("Play or pause video in preview")],
            ["U", qsTr("Mute or unmute preview")],
            ["Shift+←|Shift+→", qsTr("Seek in preview")],
        ]],
        [qsTr("Reactions & zaps"), [
            ["V", qsTr("React with 🧡 or remove latest reaction")],
            [";", qsTr("Choose reaction")],
            ["1–6", qsTr("Pick a reaction from the menu")],
            ["Shift+V", qsTr("Search emoji")],
            ["Ctrl+Shift+V", qsTr("Review reaction")],
            ["T", qsTr("Repost or undo repost")],
            ["Ctrl+Shift+T", qsTr("Review repost")],
            ["Z", qsTr("Quick zap · 21 sats")],
            ["Shift+Z", qsTr("Choose zap amount")],
            ["Alt+S", qsTr("Select a zap recipient")],
            ["W", qsTr("Wallet")],
            ["Ctrl+R", qsTr("Scan QR code in wallet setup")],
            ["Ctrl+O", qsTr("Open QR image in wallet setup")],
        ]],
        [qsTr("Post actions"), [
            ["Menu", qsTr("Post actions")],
            ["Alt+M", qsTr("Thread or profile actions")],
            ["D", qsTr("Show or hide note details")],
            ["Alt+←|Alt+→", qsTr("Switch relay in details")],
            ["Alt+Y", qsTr("Copy selected relay address")],
            ["Alt+A", qsTr("Open client shown in details")],
            ["E", qsTr("Open note activity")],
            ["1–4", qsTr("Switch note activity tabs")],
            ["Y", qsTr("Copy note link")],
            ["Shift+Y", qsTr("Copy author link")],
            ["Ctrl+Shift+S", qsTr("Share note, profile, photo or video")],
            ["Alt+L", qsTr("Copy share link")],
            ["Ctrl+Shift+Y", qsTr("Copy thread reference or npub")],
            ["Alt+O", qsTr("Open in another Nostr app")],
            ["Delete", qsTr("Hold to request deletion of your post")],
        ]],
        [qsTr("Profiles"), [
            ["A", qsTr("Account")],
            ["Shift+A", qsTr("Show account actions")],
            ["Ctrl+L", qsTr("Manage follows and mutes")],
            ["Shift+F", qsTr("Follow or unfollow author or hashtag")],
            ["Ctrl+Z", qsTr("Undo a recent unfollow")],
            ["Shift+M", qsTr("Mute selected words or author")],
            ["Shift+R", qsTr("Report account")],
            ["Shift+X", qsTr("Expand or collapse biography")],
            ["Ctrl+Shift+O", qsTr("Quoted posts in biography")],
            ["Ctrl+M", qsTr("Open profile pictures")],
            ["Shift+I", qsTr("Profile verification details")],
            ["Alt+I", qsTr("Inspect a selected identity")],
            ["Shift+W", qsTr("Open profile website")],
            ["Ctrl+Alt+Z", qsTr("Copy Lightning address")],
        ]],
        [qsTr("Photos"), [
            ["M", qsTr("Open photo")],
            ["C", qsTr("Switch between carousel and stacked photos")],
            ["Shift+←|Shift+→", qsTr("Change carousel photo")],
            ["H|J|K|L", qsTr("Select photo in grid")],
            ["Enter", qsTr("Open gallery from grid")],
            ["Shift+L", qsTr("Open thread from grid")],
        ]],
        [qsTr("Gallery"), [
            ["F", qsTr("Close gallery")],
            ["←|→", qsTr("Previous or next photo")],
            ["+|−", qsTr("Zoom in or out")],
            ["H|K", qsTr("Previous photo")],
            ["J|L", qsTr("Next photo")],
            ["N|Shift+N", qsTr("Next or previous photo at any zoom")],
            ["H|J|K|L", qsTr("Pan when zoomed in")],
            ["0", qsTr("Reset zoom")],
            ["Space", qsTr("Show or hide controls")],
            ["Alt+M", qsTr("More image actions")],
            ["A", qsTr("Show image description")],
            ["D", qsTr("Change background")],
            ["Shift+↑|Shift+↓", qsTr("Adjust brightness")],
            ["R", qsTr("Retry image")],
            ["P", qsTr("Open photo author’s profile")],
            ["Enter", qsTr("Open photo’s thread")],
            ["S", qsTr("Save photo")],
            ["Shift+S", qsTr("Save all photos")],
            ["Ctrl+C", qsTr("Copy photo file")],
            ["Y", qsTr("Copy image link")],
            ["O", qsTr("Open in browser")],
            ["Alt+O", qsTr("Open in another app")],
        ]],
        [qsTr("Audio & video"), [
            ["Ctrl+Space", qsTr("Play or pause")],
            ["Ctrl+Shift+Space", qsTr("Cycle audio speed")],
            ["Ctrl+Shift+M", qsTr("Open compact player")],
            ["Alt+H", qsTr("React to the audio post with 🧡")],
            ["F", qsTr("Fullscreen")],
            ["U", qsTr("Mute or unmute")],
        ]],
        [qsTr("Fullscreen video"), [
            ["←|→", qsTr("Seek")],
            ["↑|↓", qsTr("Change volume")],
            ["Shift+↑|Shift+↓", qsTr("Adjust brightness")],
            ["H", qsTr("Show or hide controls")],
            ["C", qsTr("Cycle subtitles")],
            ["X", qsTr("Cycle playback speed")],
            ["A", qsTr("Choose audio track")],
            ["Shift+C", qsTr("Choose subtitles")],
            ["Shift+X", qsTr("Choose playback speed")],
            ["S", qsTr("Save video")],
            ["Shift+S", qsTr("Cancel video save or copy")],
            ["Ctrl+C", qsTr("Copy video file")],
            ["Y", qsTr("Copy video URL")],
            ["Alt+O", qsTr("Open in another app")],
        ]],
        [qsTr("Notifications"), [
            ["Ctrl+F", qsTr("Search notifications")],
            ["Esc", qsTr("Finish editing search")],
            ["Alt+1–5", qsTr("Toggle notification filters")],
            ["Alt+0", qsTr("Clear notification filters")],
            ["Alt+N", qsTr("Cycle notices")],
            ["Alt+Shift+N", qsTr("Pause or resume notice")],
            ["Alt+C", qsTr("Copy notice details")],
        ]],
        [qsTr("Apps & issues"), [
            ["Alt+Z", qsTr("Open app listing in Zapstore")],
            ["Alt+W", qsTr("Open app website")],
            ["Alt+G", qsTr("Open app source")],
            ["Ctrl+I", qsTr("Feather tracker")],
            ["I", qsTr("Current repository")],
            ["Ctrl+Shift+I", qsTr("Draft a bug report")],
            ["Alt+0", qsTr("All issues")],
            ["Alt+1", qsTr("Open issues")],
            ["Alt+2", qsTr("Closed issues")],
            ["Ctrl+↓", qsTr("Load 100 more issues")],
        ]]
    ]
    property int chosen: -1
    function start() {
        chosen = -1
        search.clear()
        search.forceActiveFocus()
        rows.positionViewAtBeginning()
    }
    function scrollBy(distance) {
        chosen = -1
        rows.contentY = rows.originY + Math.max(0, Math.min(rows.contentHeight - rows.height,
            rows.contentY - rows.originY + distance))
    }
    readonly property var entries: {
        const query = search.text.trim().toLowerCase().replace(/\s*\+\s*/g, "+")
        const words = query.split(/\s+/)
        const result = []
        for (const [heading, shortcuts] of groups) {
            let first = true
            for (const [binding, action] of shortcuts) {
                const keys = binding.split("|")
                const haystack = (action + " " + keys.join(" ")).toLowerCase()
                const section = heading.toLowerCase()
                if (query.length === 1) {
                    if (!keys.some(key => key.toLowerCase() === (query === "-" ? "−" : query))) continue
                } else if (query !== section && !words.every(word =>
                    haystack.includes(word) || (words.length > 1 && section.includes(word)))) continue
                result.push({ heading, first, keys, action })
                first = false
            }
        }
        return result
    }
    function jump(heading) {
        const index = entries.findIndex(entry => entry.heading === heading)
        if (index < 0) return
        chosen = groups.findIndex(group => group[0] === heading)
        rows.positionViewAtIndex(index, ListView.Beginning)
        search.forceActiveFocus()
    }

    function cycle(direction) {
        const at = sections.currentIndex
        jump(groups[(at + direction + groups.length) % groups.length][0])
    }
    Shortcut {
        enabled: guide.visible
        sequence: "Ctrl+F"
        onActivated: { search.forceActiveFocus(); search.selectAll() }
    }
    Shortcut {
        enabled: guide.visible && !search.text
        sequence: "Ctrl+Tab"
        onActivated: guide.cycle(1)
    }
    Shortcut {
        enabled: guide.visible && !search.text
        sequence: "Ctrl+Shift+Tab"
        onActivated: guide.cycle(-1)
    }

    RowLayout {
        id: title
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: guide.inset; rightMargin: 10; topMargin: 8 }
        height: 44
        Label {
            Layout.fillWidth: true
            text: qsTr("Keyboard shortcuts")
            font.pixelSize: 18
            font.weight: Font.DemiBold
            color: guide.ink
            Accessible.role: Accessible.Heading
        }
        ToolButton {
            icon.source: "icons/close.svg"
            icon.color: guide.muted
            Accessible.name: qsTr("Close")
            onClicked: guide.dismiss()
        }
    }
    RowLayout {
        id: filter
        anchors { left: parent.left; right: parent.right; top: title.bottom; margins: guide.inset; topMargin: 2 }
        height: 44
        spacing: 10
        ControlsImpl.IconImage {
            source: "icons/search.svg"
            color: guide.muted
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
        }
        TextInput {
            id: search
            Layout.fillWidth: true
            Layout.fillHeight: true
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            selectByMouse: true
            color: guide.ink
            Accessible.name: prompt.text
            Label {
                id: prompt
                anchors.verticalCenter: parent.verticalCenter
                visible: !search.displayText
                text: qsTr("Search actions or keys")
                color: guide.muted
                Accessible.ignored: true
            }
            onTextChanged: { guide.chosen = -1; Qt.callLater(rows.positionViewAtBeginning) }
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Down) guide.scrollBy(34)
                else if (event.key === Qt.Key_Up) guide.scrollBy(-34)
                else if (event.key === Qt.Key_PageDown) guide.scrollBy(rows.height - 44)
                else if (event.key === Qt.Key_PageUp) guide.scrollBy(44 - rows.height)
                else if (event.key === Qt.Key_Escape && text) clear()
                else return
                event.accepted = true
            }
        }
        ToolButton {
            visible: !!search.text
            icon.source: "icons/close.svg"
            icon.color: guide.muted
            Accessible.name: qsTr("Clear search")
            onClicked: { search.clear(); search.forceActiveFocus() }
        }
    }
    Rectangle {
        anchors.top: filter.bottom
        height: 1
        width: parent.width
        color: guide.rule
    }
    ListView {
        id: sections
        visible: guide.wide && !search.text.trim()
        anchors { top: filter.bottom; bottom: parent.bottom; left: parent.left; margins: 12 }
        width: 168
        clip: true
        model: guide.groups
        boundsBehavior: Flickable.StopAtBounds
        currentIndex: guide.chosen >= 0 ? guide.chosen : rows.atYBeginning ? 0 : rows.atYEnd ? count - 1 : guide.groups.findIndex(group =>
            group[0] === guide.entries[rows.indexAt(1, rows.contentY + 2)]?.heading)
        delegate: ItemDelegate {
            id: sectionButton
            required property var modelData
            width: sections.width
            height: 36
            text: modelData[0]
            onClicked: guide.jump(text)
            contentItem: Label {
                text: sectionButton.text
                color: sectionButton.highlighted ? guide.accent : guide.muted
                font.weight: sectionButton.highlighted ? Font.DemiBold : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            highlighted: ListView.isCurrentItem
            background: Rectangle {
                radius: 8
                color: Qt.alpha(guide.accent, sectionButton.highlighted ? 0.12 : sectionButton.hovered ? 0.06 : 0)
            }
        }
    }
    Rectangle {
        visible: sections.visible
        x: sections.x + sections.width + 12
        anchors { top: filter.bottom; bottom: parent.bottom; bottomMargin: 16 }
        width: 1
        color: guide.rule
    }
    ListView {
        id: rows
        anchors { top: filter.bottom; bottom: parent.bottom; right: parent.right; bottomMargin: 20; topMargin: 1 }
        width: guide.width - (sections.visible ? sections.width + 24 : 0)
        clip: true
        onMovementStarted: guide.chosen = -1
        model: guide.visible ? guide.entries : []
        // Let even the final topic scroll to the top when selected.
        footer: Item {
            height: search.text.trim() ? 0 : Math.max(0,
                rows.height - 44 - 34 * guide.groups[guide.groups.length - 1][1].length)
        }
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Label {
            anchors.centerIn: parent
            visible: !rows.count
            text: qsTr("No matching shortcuts")
            color: guide.muted
        }
        delegate: Item {
            id: row
            required property var modelData
            width: rows.width
            height: heading.height + Math.max(34, action.implicitHeight + 12, caps.height + 8)
            Label {
                id: heading
                x: guide.inset
                height: row.modelData.first ? 44 : 0
                visible: row.modelData.first
                text: row.modelData.heading
                verticalAlignment: Text.AlignVCenter
                font.weight: Font.DemiBold
                color: guide.accent
                Accessible.role: Accessible.Heading
            }
            Rectangle {
                x: guide.inset / 2
                y: heading.height
                width: parent.width - guide.inset
                height: parent.height - y
                radius: 5
                color: Qt.alpha(guide.accent, 0.06)
                visible: hover.hovered
            }
            HoverHandler { id: hover }
            Label {
                id: action
                x: guide.inset
                y: heading.height
                width: caps.x - x - 12
                height: parent.height - y
                text: row.modelData.action
                wrapMode: Text.Wrap
                verticalAlignment: Text.AlignVCenter
                color: guide.ink
                Accessible.name: text + ", " + row.modelData.keys.join(", ")
            }
            Row {
                id: caps
                anchors.right: parent.right
                anchors.rightMargin: guide.inset
                y: heading.height + (parent.height - heading.height - height) / 2
                spacing: 5
                Repeater {
                    model: row.modelData.keys
                    delegate: Rectangle {
                        required property string modelData
                        width: Math.max(26, key.implicitWidth + 14)
                        height: Math.max(24, key.implicitHeight + 6)
                        radius: 5
                        color: Qt.alpha(guide.ink, 0.055)
                        border.color: guide.rule
                        Label {
                            id: key
                            anchors.centerIn: parent
                            text: parent.modelData
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            color: guide.ink
                            Accessible.ignored: true
                        }
                    }
                }
            }
        }
    }
}
