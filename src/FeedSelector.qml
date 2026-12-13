import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Rectangle {
    id: selector
    required property string page
    required property bool profile
    property bool topic: false
    required property var discovered
    required property color tint
    required property color secondary
    property bool mainFeed: false
    property bool swiping: false
    required property bool animate
    property real swipeOffset: 0
    readonly property int direction: LayoutMirroring.enabled ? -1 : 1
    signal navigate(string page)
    signal returnToPosts()
    readonly property var all: [
        ["search", "search", qsTr("Search")], ["notifications", "bell", qsTr("Notifications")],
        ["home", profile || topic ? "posts" : "birdhouse", qsTr("Posts")], ["photos", "photo", qsTr("Photos")],
        ["videos", "video", qsTr("Videos")], ["zaps", "bolt", qsTr("Zap activity")],
        ["highlights", "highlight", qsTr("Highlights")],
        ["articles", "article", qsTr("Articles")], ["replies", "chat", qsTr("Replies")],
        ["reposts", "repost", qsTr("Reposts")], ["podcasts", "podcast", qsTr("Podcasts")],
        ["voice", "voice", qsTr("Voice")],
        ["polls", "polls", qsTr("Polls")], ["recipes", "recipe", qsTr("Recipes")],
        ["attestations", "attest", qsTr("Attestations")], ["reactions", "heart", qsTr("Reactions")],
        ["hashtags", "hashtag", qsTr("Hashtags")], ["bookmarks", "bookmark", qsTr("Public bookmarks")],
        ["saved", "save", qsTr("Saved locally")], ["people", "people", qsTr("People")],
        ["apps", "apps", qsTr("Apps")], ["projects", "project-code", qsTr("Projects")], ["issues", "bug-report", qsTr("Issues")],
        ["emoji", "emoji", qsTr("Emoji packs")]
    ]
    readonly property string selectedPage: page === "profile" || (topic && page === "search") ? "home" : page
    function mainTabs(names) {
        return all.filter(f => ["search", "notifications", "home", "photos", "videos", "saved"].includes(f[0])
                          || names.includes(f[0])).map(f => f[0])
    }
    readonly property var availableFeeds: {
        if (!profile && !topic) {
            const names = mainTabs(discovered.concat(selectedPage))
            return all.filter(f => names.includes(f[0]))
        }
        const available = all.filter(f => {
            const name = f[0]
            if (["search", "notifications", "saved"].includes(name)) return false
            return name === "home" || name === selectedPage || discovered.includes(name)
        })
        if (profile) {
            const replies = available.findIndex(f => f[0] === "replies")
            if (replies > 1) available.splice(1, 0, available.splice(replies, 1)[0])
        }
        return available
    }
    // A relay can discover a new category between press and release. Keep
    // the same button under the pointer until the gesture has settled.
    property var feeds: []
    property bool holding: false
    readonly property bool interacting: holding || drag.active || wheel.active || swiping || settling.running
    property bool updating: false
    function syncFeeds() {
        if (interacting) return
        if (feeds.length === availableFeeds.length && feeds.every((item, i) => item === availableFeeds[i])) return
        // New categories can shift a page's index without changing the page.
        // Re-anchor immediately instead of animating through unrelated feeds.
        updating = true
        feeds = availableFeeds
        updating = false
    }
    Component.onCompleted: syncFeeds()
    onAvailableFeedsChanged: syncFeeds()
    onInteractingChanged: if (!interacting) Qt.callLater(syncFeeds)
    readonly property int index: Math.max(0, feeds.findIndex(f => f[0] === selectedPage))
    // Position, size and opacity follow the same fractional page throughout
    // a drag, a keyboard jump, and the final snap to a page.
    property real progress: Math.max(0, Math.min(feeds.length - 1, index +
        (drag.active ? -direction * drag.activeTranslation.x / step : swipeOffset)))
    Behavior on progress {
        enabled: selector.animate && !selector.updating && !drag.active && !selector.swipeOffset
        NumberAnimation { id: settling; duration: 170; easing.type: Easing.OutCubic }
    }
    readonly property int slots: mainFeed ? 5 : Math.max(1, Math.floor(width / 60))
    readonly property real start: Math.max(0, Math.min(feeds.length - slots, progress - Math.floor((slots - 1) / 2)))
    readonly property real step: mainFeed ? 48 : width / slots
    width: mainFeed ? Math.min(5, feeds.length) * 48 : (parent?.width ?? 0)
    height: 48
    radius: mainFeed ? height / 2 : 0
    function move(delta) {
        const next = index + delta
        if (next >= 0 && next < feeds.length) navigate(feeds[next][0])
    }
    function cycle(delta) {
        const pages = feeds.map(f => f[0])
        const from = pages.indexOf(selectedPage)
        const next = from < 0 ? (delta > 0 ? 0 : pages.length - 1)
            : (from + delta + pages.length) % pages.length
        if (next !== from) navigate(pages[next])
    }
    Item {
        anchors.fill: parent
        clip: true
        Rectangle {
            visible: !selector.mainFeed
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: selector.secondary
            opacity: 0.22
        }
        Rectangle {
            visible: !selector.mainFeed && selector.feeds.length > 0
            anchors.bottom: parent.bottom
            width: selector.step
            height: 2
            color: selector.tint
            readonly property real position: selector.progress - selector.start
            x: selector.direction > 0 ? position * width : parent.width - (position + 1) * width
        }
        Row {
            x: selector.direction > 0 ? -selector.start * selector.step
                : parent.width - (selector.feeds.length - selector.start) * selector.step
            Repeater {
                model: selector.visible ? selector.feeds : []
                delegate: ToolButton {
                    id: tab
                    required property int index
                    required property var modelData
                    readonly property real distance: Math.abs(index - selector.progress)
                    width: selector.step
                    height: selector.height
                    focusPolicy: Qt.NoFocus
                    opacity: hovered || !selector.mainFeed ? 1
                        : distance < 1 ? 1 - distance * 0.58 : Math.max(0.16, 0.42 - (distance - 1) * 0.26)
                    Accessible.name: modelData[2]
                    Accessible.selected: index === Math.round(selector.progress)
                    Accessible.description: selector.mainFeed ? qsTr("Right-click or press Home to return to Posts") : ""
                    // Qt exposes a secondary toggle action, but no long-press action.
                    Accessible.onToggleAction: if (selector.mainFeed) selector.returnToPosts()
                    ToolTip.visible: hovered
                    ToolTip.delay: 350
                    ToolTip.text: modelData[2]
                    icon.source: "qrc:/icons/" + modelData[1] + ".svg"
                    icon.width: 24
                    icon.height: 24
                    Binding { target: tab.contentItem; property: "scale"; value: selector.mainFeed ? 1 - Math.min(1, tab.distance) / 6 : 1 }
                    icon.color: distance < 0.5 || hovered ? selector.tint : selector.secondary
                    background: Rectangle {
                        radius: selector.mainFeed ? height / 2 : 0
                        color: selector.tint
                        opacity: tab.hovered ? 0.1 : 0
                    }
                    property bool held: false
                    onPressedChanged: {
                        if (pressed) held = false
                        selector.holding = pressed
                    }
                    onPressAndHold: if (selector.mainFeed && !drag.active) {
                        held = true
                        selector.returnToPosts()
                    }
                    RightClick { enabled: selector.mainFeed; onTriggered: selector.returnToPosts() }
                    onClicked: if (!held) selector.navigate(modelData[0])
                }
            }
        }
        DragHandler {
            id: drag
            target: null
            yAxis.enabled: false
            property real landing: 0
            onActiveTranslationChanged: if (active) {
                const flick = Math.max(-3, Math.min(3, centroid.velocity.x * 0.12 / selector.step))
                landing = selector.index - selector.direction * (activeTranslation.x / selector.step + flick)
            }
            onActiveChanged: if (active) landing = selector.index
            onGrabChanged: (transition, point) => {
                if (transition !== PointerDevice.UngrabExclusive || point.state !== EventPoint.Released) return
                const at = Math.max(0, Math.min(selector.feeds.length - 1, Math.round(landing)))
                if (at !== selector.index && selector.feeds[at]) selector.navigate(selector.feeds[at][0])
            }
        }
        WheelHandler {
            id: wheel
            onWheel: event => {
                const amount = event.angleDelta.y || -event.angleDelta.x
                if (Math.abs(amount) >= 60) selector.move(amount > 0 ? -1 : 1)
            }
        }
    }
}
