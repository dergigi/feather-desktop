pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material
import QtMultimedia

// Private drafts do not register a media session or feed playback history.
// Linked previews use the same validated media devices as feed playback.
Item {
    id: view
    property int lease: 0
    property string failure: ""
    property real progress: 0
    property bool autoplay: false
    property bool muted: false
    readonly property bool foreground: visible && Window.active
    property bool streaming: false
    property bool segmented: false
    readonly property MediaPlayer player: decoder.item as MediaPlayer
    readonly property bool ready: !!player && !failure && player.duration > 0
    Material.theme: Material.Dark
    Material.accent: "#79c4f2"

    function release() {
        autoplay = false
        // Wake a blocked range read before tearing down the decoder.
        const token = lease
        lease = 0
        if (token) streamCache.release(token)
        player?.stop()
        decoder.active = false
        streaming = segmented = false
    }
    function open(owner, file) {
        release()
        failure = ""
        progress = 0
        autoplay = true
        if (file.linked) {
            lease = streamCache.acquire(owner, file.source)
        } else if (file.source?.startsWith("file:///")) {
            decoder.active = true
            player.source = file.source
        } else failure = qsTr("Video unavailable")
    }
    function toggle() {
        if (!foreground || !ready) return
        if (player.playing) player.pause()
        else {
            if (player.mediaStatus === MediaPlayer.EndOfMedia) player.position = 0
            player.play()
        }
    }
    function seek(position) {
        if (ready && player.seekable) player.position = Math.max(0, Math.min(position, player.duration))
    }
    function time(ms) {
        const seconds = Math.max(0, Math.floor(ms / 1000))
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
    }
    onForegroundChanged: if (!foreground) {
        autoplay = false
        if (player?.playing) player.pause()
    }
    Component.onDestruction: release()
    Connections {
        target: streamCache
        function onWithdrawn(id) {
            if (id !== view.lease) return
            view.autoplay = view.foreground && (view.autoplay || !!view.player?.playing)
            view.streaming = false
            decoder.active = false
            view.progress = 0
        }
        function onSegmented(id, live, duration) {
            if (id === view.lease) view.segmented = true
        }
        function onAvailable(id, local, error) {
            if (id !== view.lease) return
            if (error) {
                view.failure = error
                view.release()
            } else if (local.toString()) {
                decoder.active = true
                view.player.source = local
            } else if (view.segmented) {
                // A link with a video suffix can still return a playlist.
                streamCache.waitForFile(id)
            } else {
                decoder.active = true
                view.streaming = true
                if (!streamCache.attach(id, view.player)) view.waitForFile(id)
            }
        }
        function onProgress(id, fraction) { if (id === view.lease) view.progress = fraction }
    }
    function waitForFile(id) {
        if (id !== lease || !streaming) return
        streaming = false
        streamCache.waitForFile(id)
        decoder.active = false
    }
    // A fresh device per selection keeps late decoder callbacks from
    // changing the next attachment when paging through a draft.
    Loader {
        id: decoder
        active: false
        sourceComponent: MediaPlayer {
            id: media
            videoOutput: output
            audioOutput: AudioOutput { muted: view.muted }
            onErrorOccurred: {
                if (media !== view.player || !decoder.active) return
                if (view.streaming) Qt.callLater(view.waitForFile, view.lease)
                else view.failure = qsTr("Can't play this clip")
            }
            onMediaStatusChanged: {
                if (media === view.player && mediaStatus === MediaPlayer.LoadedMedia
                    && view.autoplay && view.foreground) {
                    view.autoplay = false
                    play()
                }
            }
        }
    }
    VideoOutput {
        id: output
        anchors.fill: parent
        anchors.bottomMargin: bar.height
        fillMode: VideoOutput.PreserveAspectFit
        TapHandler { enabled: view.ready; onTapped: view.toggle() }
    }
    BusyIndicator {
        anchors.centerIn: output
        running: !view.ready && !view.failure
    }
    Label {
        anchors.centerIn: output
        color: "white"
        width: parent.width - 44
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: view.failure
        textFormat: Text.PlainText
    }
    component Control: ToolButton {
        required property string hint
        icon.color: "white"
        Accessible.name: hint
        ToolTip.visible: hovered
        ToolTip.text: hint
        focusPolicy: Qt.NoFocus
    }
    RowLayout {
        id: bar
        anchors.bottom: parent.bottom
        width: parent.width
        spacing: 4
        Control {
            icon.source: view.player?.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
            hint: view.player?.playing ? qsTr("Pause") : qsTr("Play")
            enabled: view.ready
            onClicked: view.toggle()
        }
        Slider {
            id: timeline
            Layout.fillWidth: true
            Layout.minimumWidth: 48
            enabled: view.ready && view.player.seekable
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Video position")
            to: Math.max(1, view.player?.duration || 0)
            value: view.player?.position || 0
            live: false
            onMoved: view.seek(value)
        }
        Label {
            color: "white"
            text: view.ready ? view.time(timeline.pressed ? timeline.position * timeline.to : view.player.position)
                + " / " + view.time(view.player.duration) : view.progress > 0 ? Math.round(view.progress * 100) + "%" : ""
        }
        Control {
            icon.source: view.muted ? "qrc:/icons/mute.svg" : "qrc:/icons/volume.svg"
            hint: view.muted ? qsTr("Unmute") : qsTr("Mute")
            onClicked: view.muted = !view.muted
        }
    }
    Shortcut { sequence: "Space"; enabled: view.foreground && view.ready; onActivated: view.toggle() }
    Shortcut { sequence: "U"; enabled: view.foreground; onActivated: view.muted = !view.muted }
    Shortcut { sequence: "Shift+Left"; enabled: view.foreground && view.ready; onActivated: view.seek(view.player.position - 5000) }
    Shortcut { sequence: "Shift+Right"; enabled: view.foreground && view.ready; onActivated: view.seek(view.player.position + 5000) }
}
