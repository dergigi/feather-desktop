pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

// Inline video shares the seek indicator. Only fullscreen handles drags
// or dims the picture, leaving vertical movement in the feed to scrolling.
Item {
    id: gestures
    required property var ownerClip
    property int brightness: 100
    readonly property bool fullscreen: !!ownerClip?.expanded
    onFullscreenChanged: {
        brightness = 100
        dismiss()
    }
    readonly property bool dragging: drag.active
    readonly property bool reporting: (drag.active || hide.running) && !!label.text
    function dismiss() { hide.stop() }
    function show(symbol, value) {
        icon.source = "qrc:/icons/" + symbol + ".svg"
        label.text = value
        hide.restart()
    }
    function dim(percent) {
        brightness = Math.max(1, Math.min(100, Math.round(percent)))
        show("brightness", brightness + "%")
    }
    function adjustBrightness(amount) { dim(brightness + amount) }
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: gestures.fullscreen && gestures.brightness < 100
        opacity: 1 - gestures.brightness / 100
    }
    Item {
        anchors.fill: parent
        // Reserve both native control bars so a slider drag never seeks twice.
        anchors.topMargin: 64
        anchors.bottomMargin: 76
        DragHandler {
            id: drag
            target: null
            enabled: gestures.ownerClip.ready && gestures.ownerClip.expanded
            maximumPointCount: 1
            dragThreshold: 2 * Application.styleHints.startDragDistance
            property string mode: ""
            property int startPosition: 0
            property int startLight: 0
            property real startVolume: 0
            property int lastVolume: -1
            property int preview: -1
            onActiveChanged: if (active) {
                mode = ""
                preview = -1
                startPosition = gestures.ownerClip.position
                startLight = gestures.brightness
                startVolume = gestures.ownerClip.level
                lastVolume = -1
                updateGesture()
            }
            onActiveTranslationChanged: if (active) updateGesture()
            function updateGesture() {
                const dx = centroid.position.x - centroid.pressPosition.x
                const dy = centroid.position.y - centroid.pressPosition.y
                if (!mode) {
                    if (Math.max(Math.abs(dx), Math.abs(dy)) < dragThreshold) return
                    mode = Math.abs(dx) > Math.abs(dy) ? "seek"
                        : centroid.pressPosition.x < gestures.width / 2 ? "brightness" : "volume"
                }
                const clip = gestures.ownerClip
                if (mode === "seek") {
                    if (!clip.player?.seekable || clip.player.duration <= 0) return
                    const duration = clip.player.duration
                    const delta = Math.min(duration, 120000) * dx / Math.max(1, gestures.width)
                    preview = Math.round(Math.max(0, Math.min(duration, startPosition + delta)))
                    gestures.show("seek", clip.time(preview))
                } else if (mode === "brightness") {
                    gestures.dim(startLight - 100 * dy / Math.max(1, gestures.height))
                } else {
                    const gain = startVolume - dy / Math.max(1, gestures.height)
                    const percent = Math.round(100 * Math.max(0, Math.min(1, gain)))
                    if (percent === lastVolume) return
                    lastVolume = percent
                    clip.level = percent / 100
                    if (percent > 0) clip.controller.listen(clip)
                    else if (clip.audible) clip.controller.audible = null
                    gestures.show(percent ? "volume" : "mute", Math.round(clip.level * 100) + "%")
                }
            }
            // Cancelled grabs, including leaving fullscreen, discard the preview.
            onGrabChanged: (transition, point) => {
                if (transition === PointerDevice.UngrabExclusive && point.state === EventPoint.Released
                    && gestures.ownerClip.expanded && preview >= 0) gestures.ownerClip.seekTo(preview)
                if (transition === PointerDevice.UngrabExclusive || transition === PointerDevice.CancelGrabExclusive) {
                    preview = -1
                    hide.restart()
                }
            }
        }
    }
    Timer { id: hide; interval: 900 }
    Rectangle {
        anchors.centerIn: parent
        visible: gestures.reporting
        radius: 24
        color: "#b3000000"
        width: row.width + 32
        height: row.height + 32
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            ControlsImpl.IconImage {
                id: icon
                width: 24; height: 24
                color: "white"
            }
            Label {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                textFormat: Text.PlainText
            }
        }
    }
}
