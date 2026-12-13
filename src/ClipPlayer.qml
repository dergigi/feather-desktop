import QtQuick
import QtMultimedia

// Loaded only when a playable file is ready. This player stays mounted as
// the enclosing controls move between the note and the fullscreen overlay.
Item {
    id: view
    property var ownerClip
    // Let the frame settle before resizing the feed row that contains it.
    property real ratio: 0
    function measure() {
        const rect = output.contentRect
        if (output.sourceRect.height > 0 && rect.height > 0) ratio = rect.width / rect.height
    }
    readonly property int duration: ownerClip?.recordingDuration || player.duration
    readonly property bool playing: player.playing
    readonly property bool seekable: !!ownerClip?.recordingDuration || player.seekable
    readonly property var videoSink: output.videoSink
    readonly property bool buffering: player.mediaStatus === MediaPlayer.StalledMedia
        || player.mediaStatus === MediaPlayer.BufferingMedia
    readonly property var subtitleTracks: trackLabels(player.subtitleTracks)
    readonly property var audioTracks: trackLabels(player.audioTracks)
    property alias audioTrack: player.activeAudioTrack
    function trackLabels(tracks) {
        const labels = []
        for (let i = 0; i < tracks.length; ++i) {
            const track = tracks[i]
            const language = track.stringValue(MediaMetaData.Language)
            const title = track.stringValue(MediaMetaData.Title)
            const label = (title || language || "").replace(/\s+/g, " ").trim().slice(0, 60)
            labels.push(label || qsTr("Track %1").arg(i + 1))
        }
        return labels.map((name, i) => labels.indexOf(name) === i ? name : name + " (" + (i + 1) + ")")
    }
    property alias subtitleTrack: player.activeSubtitleTrack
    // A completed recording still has a duration, seek range and local file.
    readonly property bool ended: player.mediaStatus === MediaPlayer.EndOfMedia && !!ownerClip?.audioOnly
    readonly property bool loaded: ended || player.mediaStatus === MediaPlayer.LoadedMedia
        || player.mediaStatus === MediaPlayer.BufferedMedia || player.mediaStatus === MediaPlayer.BufferingMedia
    property bool started: false
    function open(owner, file) {
        ownerClip = owner
        if (file.toString()) player.source = file
        else if (!streamCache.attach(owner.token, player)) owner.playerFailed(view)
    }
    function play() {
        if (ended && player.seekable) {
            ownerClip.position = 0
            player.position = 0
        }
        player.play()
    }
    function pause() { player.pause() }
    function seek(target) {
        if (player.seekable) player.position = Math.max(0, Math.min(target, player.duration))
    }
    VideoOutput {
        id: output
        onContentRectChanged: Qt.callLater(view.measure)
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
    }
    MediaPlayer {
        id: player
        videoOutput: output
        audioOutput: AudioOutput {
            volume: view.ownerClip ? view.ownerClip.level : 0
            muted: !view.ownerClip || !view.ownerClip.audible || !view.ownerClip.promoted
        }
        playbackRate: view.ownerClip ? view.ownerClip.rate : 1
        loops: view.ownerClip && !view.ownerClip.audioOnly && !view.ownerClip.segmented ? MediaPlayer.Infinite : 1
        onMediaStatusChanged: {
            if (!view.ownerClip) return
            if (mediaStatus === MediaPlayer.LoadedMedia && !view.started) {
                if (player.seekable && view.ownerClip.position > 0 && view.ownerClip.position < duration)
                    position = view.ownerClip.position
                view.started = true
                if (view.ownerClip.promoted && !view.ownerClip.paused) play()
                else pause()
            } else if (mediaStatus === MediaPlayer.EndOfMedia && view.ownerClip.audioOnly) {
                view.ownerClip.position = view.duration
                view.ownerClip.paused = true
            }
        }
        onPositionChanged: position => {
            if (view.ownerClip && view.started && view.ownerClip.promoted && view.ownerClip.token && position > 0) {
                view.ownerClip.position = view.ownerClip.recordingBase + position
                view.ownerClip.watched = true
            }
        }
        onErrorOccurred: if (view.ownerClip) view.ownerClip.playerFailed(view)
    }
}
