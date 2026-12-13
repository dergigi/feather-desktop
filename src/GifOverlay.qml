import QtQuick

// The ordinary image provider remains responsible for downloading,
// validating and caching. An animation can only replace a ready poster.
Item {
    id: overlay
    required property Image poster
    required property bool playing
    anchors.fill: parent
    property var player: null
    readonly property bool ready: !!player?.ready
    readonly property var motion: Application.styleHints.accessibility?.motionPreference
    readonly property url source: visible && playing && Window.active
        && (motion === undefined || motion !== Qt.ReducedMotion)
        && poster?.status === Image.Ready && poster.implicitWidth > 1 ? poster.source : ""
    onSourceChanged: {
        if (!player && source.toString()) player = imageMedia.gifLayer(overlay)
        if (player) player.play(source)
    }
}
