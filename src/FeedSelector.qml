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
    signal navigate(string page)
    signal returnToPosts()
    readonly property var all: [
        ["search", "search", qsTr("Search")], ["notifications", "bell", qsTr("Notifications")],
        ["home", "birdhouse", qsTr("Posts")], ["photos", "photo", qsTr("Photos")],
        ["videos", "video", qsTr("Videos")], ["zaps", "bolt", qsTr("Zap activity")],
        ["highlights", "highlight", qsTr("Highlights")],
        ["articles", "article", qsTr("Articles")], ["replies", "chat", qsTr("Replies")],
        ["reposts", "repost", qsTr("Reposts")], ["podcasts", "podcast", qsTr("Podcasts")],
        ["voice", "voice", qsTr("Voice")],
        ["polls", "polls", qsTr("Polls")], ["recipes", "recipe", qsTr("Recipes")],
        ["attestations", "attest", qsTr("Attestations")], ["reactions", "heart", qsTr("Reactions")],
        ["hashtags", "hashtag", qsTr("Hashtags")], ["bookmarks", "bookmark", qsTr("Public bookmarks")],
        ["saved", "save", qsTr("Saved locally")], ["people", "people", qsTr("People")],
        ["apps", "apps", qsTr("Apps")], ["projects", "project-code", qsTr("Projects")], ["issues", "issue", qsTr("Issues")],
        ["emoji", "emoji", qsTr("Emoji packs")]
    ]
    readonly property string selectedPage: page === "profile" || (topic && page === "search") ? "home" : page
    readonly property var availableFeeds: {
        const available = all.filter(f => {
            const name = f[0]
            if (["search", "notifications", "saved"].includes(name)) return !profile && !topic
            if (name === "home" || name === selectedPage || discovered.includes(name)) return true
            return !profile && !topic && ["photos", "videos"].includes(name)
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
    readonly property bool interacting: holding || drag.active || wheel.active || swiping
    function syncFeeds() {
        if (interacting) return
        if (feeds.length !== availableFeeds.length || feeds.some((item, i) => item !== availableFeeds[i]))
            feeds = availableFeeds
    }
    Component.onCompleted: syncFeeds()
    onAvailableFeedsChanged: syncFeeds()
    onInteractingChanged: if (!interacting) Qt.callLater(syncFeeds)
    readonly property int index: Math.max(0, feeds.findIndex(f => f[0] === selectedPage))
    readonly property real progress: Math.max(0, Math.min(feeds.length - 1,
        index - (drag.active ? drag.activeTranslation.x / step : 0)))
    readonly property real start: Math.max(0, Math.min(feeds.length - 5, progress - 2))
    readonly property int step: mainFeed ? 48 : 44
    width: Math.min(5, feeds.length) * step + (mainFeed ? 0 : 10)
    height: 48
    radius: height / 2
    function move(delta) {
        const next = index + delta
        if (next >= 0 && next < feeds.length) navigate(feeds[next][0])
    }
    function cycle(delta) {
        // Search opens a modal. Keep cycling among the reader pages, using the
        // requested page even while a previous tab is still sliding into place.
        const pages = feeds.map(f => f[0]).filter(name => name !== "search")
        const from = pages.indexOf(selectedPage)
        const next = from < 0 ? (delta > 0 ? 0 : pages.length - 1)
            : (from + delta + pages.length) % pages.length
        if (next !== from) navigate(pages[next])
    }
    Item {
        anchors.fill: parent
        anchors.margins: selector.mainFeed ? 0 : 4
        clip: true
        Row {
            x: (selector.mainFeed ? 0 : 1) - selector.start * selector.step
            Behavior on x { enabled: !drag.active; NumberAnimation { duration: 155; easing.type: Easing.OutCubic } }
            Repeater {
                model: selector.feeds
                delegate: ToolButton {
                    id: tab
                    required property int index
                    required property var modelData
                    readonly property real distance: Math.abs(index - selector.progress)
                    width: selector.step
                    height: selector.mainFeed ? 48 : 40
                    focusPolicy: Qt.NoFocus
                    opacity: hovered ? 1 : !selector.mainFeed ? Math.max(0.48, 1 - distance * 0.26)
                        : distance < 1 ? 1 - distance * 0.58 : Math.max(0.16, 0.42 - (distance - 1) * 0.26)
                    Accessible.name: modelData[2]
                    Accessible.selected: index === selector.index
                    Accessible.description: selector.mainFeed ? qsTr("Hold or press Home to return to Posts") : ""
                    // Qt exposes a secondary toggle action, but no long-press action.
                    Accessible.onToggleAction: if (selector.mainFeed) selector.returnToPosts()
                    ToolTip.visible: hovered
                    ToolTip.delay: 350
                    ToolTip.text: modelData[2]
                    icon.source: "qrc:/icons/" + modelData[1] + ".svg"
                    readonly property int glyphSize: Math.max(20, Math.round(24 - distance * 4))
                    icon.width: glyphSize
                    icon.height: glyphSize
                    icon.color: distance < 0.5 || hovered ? selector.tint : selector.secondary
                    background: Rectangle {
                        radius: height / 2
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
                landing = selector.index - activeTranslation.x / selector.step - flick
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
