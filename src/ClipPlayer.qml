import QtQuick
import QtMultimedia

// Loaded only when a playable file is ready. This player stays mounted as
// the enclosing controls move between the note and the fullscreen overlay.
Item {
    id: view
    property var ownerClip
    readonly property real ratio: output.sourceRect.height > 0 ? output.sourceRect.width / output.sourceRect.height : 0
    readonly property int duration: player.duration
    readonly property bool playing: player.playing
    readonly property bool seekable: player.seekable
    readonly property bool loaded: player.mediaStatus === MediaPlayer.LoadedMedia
        || player.mediaStatus === MediaPlayer.BufferedMedia || player.mediaStatus === MediaPlayer.BufferingMedia
    property bool started: false
    function open(owner, file) {
        ownerClip = owner
        player.source = file
    }
    function play() { player.play() }
    function pause() { player.pause() }
    function seek(target) {
        if (player.seekable) player.position = Math.max(0, Math.min(target, player.duration))
    }
    VideoOutput {
        id: output
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
    }
    MediaPlayer {
        id: player
        videoOutput: output
        audioOutput: AudioOutput {
            volume: view.ownerClip ? view.ownerClip.level : 0
            muted: !view.ownerClip || !view.ownerClip.audible
        }
        playbackRate: view.ownerClip ? view.ownerClip.rate : 1
        loops: view.ownerClip && !view.ownerClip.audioOnly ? MediaPlayer.Infinite : 1
        onMediaStatusChanged: {
            if (!view.ownerClip) return
            if (mediaStatus === MediaPlayer.LoadedMedia && !view.started) {
                if (seekable && view.ownerClip.position > 0 && view.ownerClip.position < duration)
                    position = view.ownerClip.position
                view.started = true
                if (!view.ownerClip.paused) play()
            } else if (mediaStatus === MediaPlayer.EndOfMedia && view.ownerClip.audioOnly) {
                view.ownerClip.position = 0
                view.ownerClip.paused = true
            }
        }
        onPositionChanged: {
            if (view.ownerClip && view.started && videoOutput && view.ownerClip.token && position > 0) {
                view.ownerClip.position = position
                view.ownerClip.watched = true
            }
        }
        onErrorOccurred: if (view.ownerClip) view.ownerClip.error = qsTr("Can't play this clip")
    }
}
