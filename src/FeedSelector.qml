import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Rectangle {
    id: selector
    required property string page
    required property bool profile
    required property var discovered
    required property color tint
    required property color secondary
    signal navigate(string page)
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
        ["apps", "apps", qsTr("Apps")], ["projects", "project", qsTr("Projects")], ["issues", "issue", qsTr("Issues")],
        ["emoji", "emoji", qsTr("Emoji packs")]
    ]
    readonly property var feeds: {
        const available = all.filter(f => {
            if (profile) return f[0] === "home" || f[0] === page || discovered.includes(f[0])
            return ["search","notifications","home","photos","videos","saved",page].includes(f[0])
                || discovered.includes(f[0])
        })
        if (profile) {
            const replies = available.findIndex(f => f[0] === "replies")
            if (replies > 1) available.splice(1, 0, available.splice(replies, 1)[0])
        }
        return available
    }
    readonly property int index: Math.max(0, feeds.findIndex(f => f[0] === (page === "profile" ? "home" : page)))
    readonly property real progress: Math.max(0, Math.min(feeds.length - 1,
        index - (drag.active ? drag.activeTranslation.x / step : 0)))
    readonly property real start: Math.max(0, Math.min(feeds.length - 5, progress - 2))
    readonly property int step: 44
    width: Math.min(5, feeds.length) * step + 10
    height: 48
    radius: height / 2
    function move(delta) {
        const next = index + delta
        if (next >= 0 && next < feeds.length) navigate(feeds[next][0])
    }
    Item {
        anchors.fill: parent
        anchors.margins: 4
        clip: true
        Row {
            x: 1 - selector.start * selector.step
            Behavior on x { enabled: !drag.active; NumberAnimation { duration: 155; easing.type: Easing.OutCubic } }
            Repeater {
                model: selector.feeds
                delegate: ToolButton {
                    id: tab
                    required property int index
                    required property var modelData
                    readonly property real distance: Math.abs(index - selector.progress)
                    width: selector.step
                    height: 40
                    focusPolicy: Qt.NoFocus
                    opacity: hovered ? 1 : Math.max(0.48, 1 - distance * 0.26)
                    Accessible.name: modelData[2]
                    Accessible.selected: index === selector.index
                    ToolTip.visible: hovered
                    ToolTip.delay: 350
                    ToolTip.text: modelData[2]
                    icon.source: "qrc:/icons/" + modelData[1] + ".svg"
                    icon.width: Math.max(20, Math.round(24 - distance * 4))
                    icon.height: icon.width
                    icon.color: distance < 0.5 || hovered ? selector.tint : selector.secondary
                    background: Rectangle {
                        radius: height / 2
                        color: selector.tint
                        opacity: tab.hovered ? 0.1 : 0
                    }
                    onClicked: selector.navigate(modelData[0])
                }
            }
        }
        DragHandler {
            id: drag
            target: null
            yAxis.enabled: false
            property real landing: 0
            onActiveTranslationChanged: if (active) {
                const flick = Math.max(-1, Math.min(1, centroid.velocity.x / 1100))
                landing = selector.index - activeTranslation.x / selector.step - flick
            }
            onActiveChanged: {
                if (active) landing = selector.index
                else {
                    const at = Math.max(0, Math.min(selector.feeds.length - 1, Math.round(landing)))
                    if (at !== selector.index && selector.feeds[at]) selector.navigate(selector.feeds[at][0])
                }
            }
        }
        WheelHandler {
            onWheel: event => {
                const amount = event.angleDelta.y || -event.angleDelta.x
                if (Math.abs(amount) >= 60) selector.move(amount > 0 ? -1 : 1)
            }
        }
    }
}
