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
    readonly property bool playing: !skipping && player.playing
    readonly property bool seekable: !!ownerClip?.recordingDuration || player.seekable
    readonly property var videoSink: skipping ? null : output.videoSink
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
    readonly property bool loaded: !skipping && (ended || player.mediaStatus === MediaPlayer.LoadedMedia
        || player.mediaStatus === MediaPlayer.BufferedMedia || player.mediaStatus === MediaPlayer.BufferingMedia)
    // An unfinished HLS recording is sequential. Decode from the preceding
    // cut without presenting frames or sound until we reach the requested time.
    property int skipUntil: 0
    readonly property bool skipping: skipUntil > 0
    property real skipRate: 1
    function advance(position) {
        const left = skipUntil - position
        if (left > 0) {
            skipRate = Math.min(16, Math.max(1, left / 100))
            return
        }
        if (ownerClip.paused || !ownerClip.promoted) player.pause()
        skipUntil = 0
    }
    property bool started: false
    function open(owner, file) {
        ownerClip = owner
        if (owner.recordingDuration && !file.toString()) {
            skipUntil = Math.max(0, owner.position - owner.recordingBase)
            if (skipping) advance(0)
        }
        if (file.toString()) player.source = file
        else if (!streamCache.attach(owner.token, player)) owner.playerFailed(view)
    }
    function play() {
        if (player.mediaStatus === MediaPlayer.EndOfMedia && ownerClip.recordingDuration) {
            ownerClip.seekTo(0)
            return
        }
        if (ended && player.seekable) {
            ownerClip.position = 0
            player.position = 0
        }
        player.play()
    }
    function pause() { if (!skipping || !ownerClip?.token) player.pause() }
    function seek(target) {
        if (player.seekable) player.position = Math.max(0, Math.min(target, player.duration))
    }
    VideoOutput {
        id: output
        visible: !view.skipping
        onContentRectChanged: Qt.callLater(view.measure)
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
    }
    MediaPlayer {
        id: player
        videoOutput: output
        audioOutput: AudioOutput {
            volume: view.ownerClip ? view.ownerClip.level : 0
            muted: view.skipping || !view.ownerClip || !view.ownerClip.audible || !view.ownerClip.promoted
        }
        playbackRate: view.skipping ? view.skipRate : view.ownerClip ? view.ownerClip.rate : 1
        loops: view.ownerClip && !view.ownerClip.audioOnly && !view.ownerClip.segmented ? MediaPlayer.Infinite : 1
        onMediaStatusChanged: {
            if (!view.ownerClip) return
            if (mediaStatus === MediaPlayer.LoadedMedia && !view.started) {
                const target = view.ownerClip.position
                if (!view.ownerClip.recordingDuration && player.seekable && target > 0 && target < duration) {
                    const start = streamCache.decoderStart(view.ownerClip.token, target)
                    if (start < target) {
                        view.skipUntil = target
                        view.advance(start)
                    }
                    if (start > 0) position = start
                }
                view.started = true
                if (view.skipping || (view.ownerClip.promoted && !view.ownerClip.paused)) play()
                else pause()
            } else if (mediaStatus === MediaPlayer.EndOfMedia && view.skipping) {
                // A rounded playlist duration can extend past the last frame.
                view.skipUntil = 0
                view.ownerClip.position = view.duration
                view.ownerClip.paused = true
            } else if (mediaStatus === MediaPlayer.EndOfMedia && view.ownerClip.audioOnly) {
                view.ownerClip.position = view.duration
                view.ownerClip.paused = true
            } else if (mediaStatus === MediaPlayer.EndOfMedia && view.ownerClip.recordingDuration) {
                // A sequential device cannot loop itself. Reopen the first
                // segment after the decoder finishes delivering this frame.
                Qt.callLater(() => {
                    const clip = view.ownerClip
                    if (clip?.player === view && clip.promoted && !clip.paused && clip.recordingDuration
                            && player.mediaStatus === MediaPlayer.EndOfMedia) clip.seekTo(0)
                })
            }
        }
        onPositionChanged: position => {
            if (view.ownerClip && view.started && view.skipping) {
                view.advance(position)
                if (view.skipping) return
            }
            if (view.ownerClip && view.started && view.ownerClip.promoted && view.ownerClip.token && position > 0) {
                view.ownerClip.position = view.ownerClip.recordingBase + position
                view.ownerClip.watched = true
            }
        }
        onErrorOccurred: if (view.ownerClip) view.ownerClip.playerFailed(view)
    }
}
