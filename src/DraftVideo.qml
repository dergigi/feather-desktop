pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material
import QtMultimedia

// Private drafts do not register a media session or feed playback history.
// The decoder sees only a selected local file or a validated cache file.
Item {
    id: view
    property int lease: 0
    property string failure: ""
    property real progress: 0
    property bool autoplay: false
    readonly property bool foreground: visible && Window.active
    readonly property bool ready: !!player.source.toString() && !failure && player.duration > 0
    Material.theme: Material.Dark
    Material.accent: "#79c4f2"

    function release() {
        autoplay = false
        player.stop()
        player.source = ""
        if (lease) streamCache.release(lease)
        lease = 0
    }
    function open(owner, file) {
        release()
        failure = ""
        progress = 0
        autoplay = true
        if (file.linked) {
            lease = streamCache.acquire(owner, file.source)
        } else if (file.source?.startsWith("file:///")) player.source = file.source
        else failure = qsTr("Video unavailable")
    }
    function toggle() {
        if (!foreground || failure) return
        if (player.playing) player.pause()
        else {
            if (player.mediaStatus === MediaPlayer.EndOfMedia) player.position = 0
            player.play()
        }
    }
    function seek(position) {
        if (player.seekable) player.position = Math.max(0, Math.min(position, player.duration))
    }
    function time(ms) {
        const seconds = Math.max(0, Math.floor(ms / 1000))
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
    }
    onForegroundChanged: if (!foreground) {
        autoplay = false
        if (player.playing) player.pause()
    }
    Component.onDestruction: release()
    Connections {
        target: streamCache
        function onAvailable(id, local, error) {
            if (id !== view.lease) return
            if (error) view.failure = error
            else if (local.toString()) player.source = local
            else streamCache.waitForFile(id) // Scrubbing needs the complete file.
        }
        function onProgress(id, fraction) { if (id === view.lease) view.progress = fraction }
    }
    MediaPlayer {
        id: player
        videoOutput: output
        audioOutput: AudioOutput { id: sound }
        onErrorOccurred: view.failure = qsTr("Can't play this clip")
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.LoadedMedia && view.autoplay && view.foreground) {
                view.autoplay = false
                play()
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
            icon.source: player.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
            hint: player.playing ? qsTr("Pause") : qsTr("Play")
            enabled: view.ready
            onClicked: view.toggle()
        }
        Slider {
            id: timeline
            Layout.fillWidth: true
            Layout.minimumWidth: 48
            enabled: view.ready && player.seekable
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Video position")
            to: Math.max(1, player.duration)
            value: player.position
            live: false
            onMoved: view.seek(value)
        }
        Label {
            color: "white"
            text: view.ready ? view.time(timeline.pressed ? timeline.position * timeline.to : player.position)
                + " / " + view.time(player.duration) : view.progress > 0 ? Math.round(view.progress * 100) + "%" : ""
        }
        Control {
            icon.source: sound.muted ? "qrc:/icons/mute.svg" : "qrc:/icons/volume.svg"
            hint: sound.muted ? qsTr("Unmute") : qsTr("Mute")
            onClicked: sound.muted = !sound.muted
        }
    }
    Shortcut { sequence: "Space"; enabled: view.foreground && view.ready; onActivated: view.toggle() }
    Shortcut { sequence: "U"; enabled: view.foreground; onActivated: sound.muted = !sound.muted }
    Shortcut { sequence: "Shift+Left"; enabled: view.foreground; onActivated: view.seek(player.position - 5000) }
    Shortcut { sequence: "Shift+Right"; enabled: view.foreground; onActivated: view.seek(player.position + 5000) }
}
