pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: self
    required property var controller
    required property string sourceUrl
    required property bool audioOnly
    required property bool selected
    required property string poster
    property color surround: theme.light ? "#ffffff" : "#10171c"
    property string description: ""
    property string noteId: ""
    property string avatar: ""
    property string leasedUrl: ""
    property bool hls: false
    property var captionNames: []
    property int externalCaption: -1
    property int captionRequest: 0
    property string captionLine: ""
    readonly property var subtitleTracks: [...(player?.subtitleTracks || []), ...captionNames]
    readonly property int subtitleTrack: externalCaption >= 0 ? (player?.subtitleTracks.length || 0) + externalCaption
        : player?.subtitleTrack ?? -1
    onPositionChanged: {
        if (captionRequest && token) streamCache.captionPosition(token, position)
        if (pendingOffset >= 0 && position >= pendingOffset) Qt.callLater(adoptSegment)
    }
    onPausedChanged: if (!paused && pendingDuration) prepareSegment()
    property var trackNames: []
    property int trackIndex: -1
    property int pendingTrack: -1
    property int pendingToken: 0
    property bool pendingLive: false
    property int pendingDuration: 0
    property int pendingOffset: -1
    property int trackPercent: 0
    readonly property var audioTracks: trackNames.length ? trackNames : player?.audioTracks || []
    readonly property int audioTrack: trackNames.length ? trackIndex : player?.audioTrack ?? -1
    readonly property bool transferring: exporting || !!pendingToken
    property bool segmented: false
    property int recordingDuration: 0
    property int recordingBase: 0
    property bool recordingTail: false
    property bool live: false
    property bool promoted: false
    property bool restoreSound: false
    property var waveform: []
    property int durationMs: 0
    property string byline: ""
    property string title: ""
    property string artist: ""
    property bool persistent: false
    // Inline audio controls follow the window's player. The delegate can be
    // recycled without owning or releasing that player's download or decoder.
    readonly property var transport: audioOnly && !persistent && sourceUrl
        && controller?.audioStream?.sourceUrl === sourceUrl && controller.audioStream.noteId === noteId
        ? controller.audioStream : self
    readonly property bool expanded: controller && controller.pinned === self
    readonly property bool audible: controller && controller.audible === self
    readonly property var player: movie.item
    readonly property bool ready: !!player && player.loaded
    property int token: 0
    property url file
    property string error: ""
    property real fraction: 0
    property bool exporting: false
    property int copyPercent: -1
    readonly property string exportLabel: copyPercent >= 0 ? qsTr("Copying file · %1%").arg(copyPercent)
        : fraction > 0 && fraction < 1 ? qsTr("Downloading · %1%").arg(Math.floor(fraction * 100))
        : qsTr("Preparing file…")
    property real level: 1
    property int position: 0
    property real videoRate: 1
    readonly property real rate: audioOnly ? controller.audioRate : videoRate
    property bool paused: false
    property bool watched: false
    property bool controls: true
    property real declaredRatio: 0
    readonly property real ratio: controller?.videoRatios?.[sourceUrl] || declaredRatio || 16 / 9
    property bool initialized: false
    visible: !!sourceUrl
    height: visible ? (audioOnly ? 88 + (waveform.length ? 28 : 0) : width / ratio) : 0

    function begin(history) {
        if (token) return
        paused = !!history?.paused
        if (!audioOnly) videoRate = history?.rate || 1
        level = history?.volume ?? 1
        position = history?.position || 0
        watched = false
        error = ""
        fraction = 0
        live = segmented = false
        recordingTail = false
        recordingBase = recordingDuration = 0
        restoreSound = !!history?.audible
        leasedUrl = sourceUrl
        token = streamCache.acquire(controller.identity, leasedUrl)
        reveal()
    }
    function promote() {
        if (!token || promoted) return
        promoted = true
        if (!paused) resume()
    }
    function resume() {
        if (audioOnly || (restoreSound && !controller.audible)) controller.listen(self)
        restoreSound = false
        if (completedRecording) openRecording()
        else if (player?.started) player.play()
    }
    function stop(clearError = true) {
        if (!token) return
        cancelTrack()
        captionRequest = 0
        externalCaption = -1
        captionNames = []
        captionLine = ""
        trackNames = []
        trackIndex = -1
        controller.remember(self)
        if (audible) controller.audible = null
        const lease = token
        token = 0
        exporting = false
        promoted = false
        leasedUrl = ""
        streamCache.release(lease)
        player?.pause()
        movie.active = false
        file = ""
        if (clearError) error = ""
    }
    function playerFailed(view) {
        if (!token || error || view !== player) return
        if (completedRecording) { openRecording(); return }
        if (file.toString() || live) { error = qsTr("Can't play this clip"); return }
        // Some containers need a trailer before they can open. Keep the
        // download and the resume point, then try the completed file once.
        const lease = token
        Qt.callLater(() => {
            if (lease !== token || error || view !== player || !movie.active) return
            streamCache.waitForFile(token)
            movie.active = false
        })
    }
    function pause() {
        paused = true
        player?.pause()
        reveal()
    }
    function toggle() {
        if (audioOnly && !persistent) { controller.toggleAudio(self); return }
        if (error) stop()
        if (!token) {
            controller.start(self)
            if (!token) return
            if (paused) { paused = false; resume() }
        } else if (!promoted || paused) {
            paused = false
            promoted = true
            resume()
        } else pause()
        watched = true
        reveal()
    }
    function reveal() {
        controls = true
        fade.restart()
    }
    function toggleControls() {
        if (!controls) { reveal(); return }
        fade.stop()
        controls = false
    }
    function indicator(symbol, text) {
        if (!surface.gestures) { feedback(text); return }
        surface.gestures.show(symbol, text)
    }
    function sound() {
        if (transport !== self) { transport.sound(); return }
        const mute = audible
        if (!token) { toggle(); if (audioOnly || !token) return }
        if (!promoted) toggle()
        if (mute) controller.audible = null
        else {
            if (level <= 0) level = 1
            controller.listen(self)
        }
        reveal()
    }
    function adjust(amount) {
        controller.listen(self)
        level = Math.max(0, Math.min(1, level + amount))
        if (level === 0) controller.audible = null
        indicator(level ? "volume" : "mute", Math.round(level * 100) + "%")
    }
    // A paused frame can outlive its sequential device. Keep it on screen
    // until the next seek or play instead of replacing it with a blank player.
    readonly property bool completedRecording: segmented && !!file.toString()
    function openRecording() {
        movie.active = false
        segmented = false
        recordingTail = false
        recordingBase = recordingDuration = 0
        movie.active = true
    }
    function seekTo(ms) {
        if (!token || (!recordingDuration && !player?.seekable)) return
        pendingOffset = -1
        position = Math.round(Math.max(0, Math.min(ms, recordingDuration || player.duration)))
        if (pendingDuration) prepareSegment()
        if (completedRecording || (file.toString() && streamCache.decoderStart(token, position) < position)) openRecording()
        else if (recordingDuration) {
            streamCache.seekRecording(token, position)
            movie.active = false
        } else player.seek(position)
        if (controller.sessionClip === self) controller.session?.seeked(position)
        reveal()
    }
    function seek(ms) {
        if (!recordingDuration && !player?.seekable) return
        seekTo(position + ms)
        indicator("seek", (ms > 0 ? "+" : "−") + Math.abs(ms) / 1000 + " s")
    }
    function nextSubtitle() {
        if (!surface.hasTracks) return
        const index = subtitleTrack + 1
        setSubtitle(index < subtitleTracks.length ? index : -1)
    }
    function cancelTrack() {
        if (pendingToken) streamCache.release(pendingToken)
        pendingToken = 0
        pendingTrack = -1
        pendingLive = false
        pendingDuration = 0
        pendingOffset = -1
        trackPercent = 0
    }
    // Keep the current soundtrack playing while a replacement buffers.
    // Wait for a boundary ahead of the playhead. A paused frame stays
    // put until playback resumes or the complete, seekable file arrives.
    function prepareSegment() {
        pendingOffset = -1
        if (paused) return
        const lead = Math.round(500 * rate)
        streamCache.seekRecording(pendingToken, Math.min(position + lead, pendingDuration - 1), true)
    }
    function adoptSegment() {
        if (paused || !pendingToken || pendingOffset < 0 || position < pendingOffset) return
        // On a slow connection avoid replaying a long stretch. The complete
        // file will still arrive and can start at the exact playhead.
        if (position - pendingOffset > 1000) {
            pendingOffset = -1
            streamCache.waitForFile(pendingToken)
            return
        }
        adoptTrack("")
    }
    function adoptTrack(local) {
        const old = token
        movie.active = false
        token = pendingToken
        pendingToken = 0
        trackIndex = pendingTrack
        live = pendingLive
        segmented = !local.toString()
        recordingDuration = segmented ? pendingDuration : 0
        recordingTail = segmented
        recordingBase = recordingDuration ? pendingOffset : 0
        fraction = segmented ? trackPercent / 100 : 1
        cancelTrack()
        streamCache.release(old)
        captionRequest = 0
        if (segmented) position = recordingBase
        if (externalCaption >= 0) {
            captionLine = ""
            captionRequest = streamCache.selectCaption(token, externalCaption, position)
        }
        file = local
        movie.active = true
        feedback(qsTr("Audio · %1").arg(trackNames[trackIndex]))
    }
    function setAudioTrack(index) {
        if (!trackNames.length) {
            player.audioTrack = index
            feedback(qsTr("Audio · %1").arg(audioTracks[index]))
            return
        }
        if (exporting) { feedback(exportLabel); return }
        cancelTrack()
        if (index === trackIndex) return
        pendingTrack = index
        pendingToken = streamCache.switchAudio(token, index)
        reveal()
    }
    function setSubtitle(index) {
        if (index >= subtitleTracks.length || index === subtitleTrack) return
        const remote = index - player.subtitleTracks.length
        if (captionRequest || remote >= 0) {
            captionLine = ""
            externalCaption = Math.max(-1, remote)
            const request = streamCache.selectCaption(token, externalCaption, position)
            captionRequest = remote >= 0 ? request : 0
        }
        player.subtitleTrack = remote >= 0 ? -1 : index
        feedback(index < 0 ? qsTr("Subtitles off") : qsTr("Subtitles · %1").arg(subtitleTracks[index]))
    }
    function dim(amount) { surface.gestures?.adjustBrightness(amount) }
    function nextRate() {
        videoRate = controller.nextSpeed(videoRate)
        reveal()
    }
    function time(ms) {
        const sec = Math.max(0, Math.floor(ms / 1000))
        const pad = n => String(n).padStart(2, "0")
        const minutes = Math.floor(sec / 60)
        return (minutes >= 60 ? Math.floor(minutes / 60) + ":" + pad(minutes % 60) : minutes)
            + ":" + pad(sec % 60)
    }
    function cancelCopy() {
        cancelTrack()
        if (token && exporting) streamCache.cancelExport(token)
    }
    function save() {
        if (transferring) return
        if (live) { feedback(qsTr("Live streams can’t be saved")); return }
        if (ready && token) streamCache.save(token, audioOnly)
    }
    function openFile(asShare = false) {
        if (Qt.platform.os === "linux" && expanded && ready && token && !live && !transferring) controller.openFile(asShare)
    }
    function share() {
        if (live) { copy(); return }
        if (expanded && ready && !transferring) streamCache.share(token)
    }
    function copy() {
        streamCache.copy(sourceUrl)
        feedback(qsTr("Copied"))
    }
    function feedback(value) {
        surface.gestures?.dismiss()
        toast.text = value
        toastTimer.restart()
        reveal()
    }
    property ListView feedViewport: null
    Component.onCompleted: {
        // Inline clips can be nested in quotes or link previews.
        if (!persistent) {
            let item = parent
            while (item && !(item instanceof ListView)) item = item.parent
            feedViewport = item
        }
        initialized = true
        if (!persistent && sourceUrl) controller.registerClip(self)
    }
    Component.onDestruction: if (!persistent && controller && sourceUrl) controller.forget(self)
    onSourceUrlChanged: {
        if (!initialized || persistent) return
        controller.forget(self)
        if (sourceUrl) controller.registerClip(self)
    }
    onErrorChanged: if (error && initialized && controller) controller.failed(self)
    function updateVisibility() {
        if (initialized && !persistent && controller && sourceUrl) Qt.callLater(controller.plan)
    }
    onHeightChanged: updateVisibility()
    onWidthChanged: updateVisibility()
    onVisibleChanged: updateVisibility()
    Connections {
        target: streamCache
        enabled: !!self.token
        function onSubtitleOptions(id, names) {
            if (id === self.token) self.captionNames = names
        }
        function onCaptionChanged(request, text, failed) {
            if (request !== self.captionRequest) return
            self.captionLine = text
            if (failed) {
                self.externalCaption = -1
                self.captionRequest = 0
                self.feedback(qsTr("Subtitles unavailable"))
            }
        }
        function onSoundtracks(id, names, selected) {
            if (id !== self.token) return
            self.trackNames = names
            self.trackIndex = selected
        }
        function onSegmented(id, live, duration) {
            if (id === self.pendingToken) {
                self.pendingLive = live
                self.pendingDuration = live ? 0 : duration
                return
            }
            if (id !== self.token) return
            self.segmented = true
            self.live = live
            self.recordingDuration = duration
            if (live) self.position = 0
        }
        function onWithdrawn(id) {
            if (id !== self.token) return
            movie.active = false
            self.position = 0
            self.watched = false
            self.fraction = 0
        }
        function onIndependentPlayback(id) {
            if (id === self.token && self.recordingDuration && !self.recordingTail)
                self.seekTo(self.position)
        }
        function onRecordingStart(id, offset) {
            if (id === self.pendingToken) {
                self.pendingOffset = offset
                return
            }
            if (id !== self.token) return
            self.recordingBase = offset
            // The first segment also has a valid base of zero.
            self.recordingTail = true
        }
        function onAvailable(id, local, message) {
            if (id === self.pendingToken) {
                if (message) {
                    self.cancelTrack()
                    self.feedback(qsTr("Audio track unavailable"))
                    return
                }
                if (local.toString() || self.pendingLive) self.adoptTrack(local)
                else if (self.pendingOffset >= 0) self.adoptSegment()
                else if (self.pendingDuration) self.prepareSegment()
                return
            }
            if (id !== self.token) return
            self.error = message
            if (message) return
            // A recycled delegate can rejoin a recording before the download
            // finishes. Resume from its saved segment instead of frame zero.
            if (self.recordingDuration && !local.toString() && self.position > 0 && !self.recordingTail) {
                self.seekTo(self.position)
                return
            }
            self.file = local
            if (self.completedRecording) {
                if (!self.paused || !self.ready) self.openRecording()
            } else movie.active = true
        }
        function onProgress(id, progress) {
            if (id === self.pendingToken) self.trackPercent = Math.floor(progress * 100)
            if (id === self.token) self.fraction = progress
        }
    }
    Connections {
        target: streamCache
        enabled: !!self.transport.token
        function onExportProgress(id, percent) {
            if (id !== self.token) return
            self.copyPercent = percent
            self.exporting = true
        }
        function onExportEnded(id, message) {
            if (id !== self.transport.token) return
            if (id === self.token) self.exporting = false
            if (message) self.feedback(message)
        }
    }
    Timer { id: fade; interval: 3000; onTriggered: if (!self.paused) self.controls = false }
    Timer { id: toastTimer; interval: 2400 }
    Rectangle {
        id: surface
        parent: self.expanded ? self.controller.stage : self
        anchors.fill: parent
        color: self.audioOnly ? (theme.light ? "#e1f2fc" : "#203846") : "#10171c"
        radius: self.expanded ? 0 : self.audioOnly ? 20 : 12
        clip: true
        readonly property color ink: self.audioOnly && theme.light ? "#293945" : "#e5edf2"
        readonly property var gestures: gestureLoader.item
        readonly property bool showTools: !surface.gestures?.dragging && (self.audioOnly || self.controls
            || (!self.expanded && self.paused) || !self.promoted || !self.ready || !!self.error || timeline.pressed)
        readonly property bool waiting: self.expanded && !self.paused && self.promoted && !self.error
            && (!self.ready || !!self.player?.buffering)
        readonly property bool central: self.expanded && height >= 240
        readonly property bool reporting: !!surface.gestures?.reporting
        readonly property bool hasTracks: self.expanded && self.ready && self.subtitleTracks.length > 0
        RemoteImage {
            anchors.fill: parent
            visible: !self.ready && !self.audioOnly
            Accessible.role: Accessible.Graphic
            Accessible.name: self.description || qsTr("Video preview")
            Accessible.ignored: !visible || !self.poster
            requestUrl: visible ? self.poster : ""
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(900, 600)
        }
        Loader {
            id: movie
            anchors.fill: parent
            active: false
            asynchronous: true
            source: "qrc:/ClipPlayer.qml"
            onLoaded: self.player.open(self, self.file)
            onStatusChanged: if (status === Loader.Error) self.error = qsTr("Can't start media player")
        }
        Connections {
            target: self.player
            ignoreUnknownSignals: true
            function onRatioChanged() {
                if (!self.audioOnly && self.player && self.leasedUrl === self.sourceUrl)
                    self.controller?.rememberRatio(self.leasedUrl, self.player.ratio)
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: self.expanded && surface.showTools
            color: "#38000000"
        }
        Text {
            visible: self.ready && !!self.captionLine
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: surface.showTools ? Math.min(76, parent.height * 0.27) : parent.height * 0.075
            width: parent.width * 0.9
            text: self.captionLine
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            font.pixelSize: Math.min(44, Math.max(14, Math.min(parent.width / 28, parent.height / 19)))
            font.weight: Font.DemiBold
            color: "white"
            style: Text.Outline
            styleColor: "black"
        }
        Loader {
            id: gestureLoader
            anchors.fill: parent
            active: self.expanded || (!self.audioOnly && self.ready && self.promoted)
            sourceComponent: VideoGestures { ownerClip: self }
        }
        HoverHandler {
            // Qt also reports stationary hover points when video frames change.
            // Only pointer movement should bring hidden controls back.
            property point lastPosition: Qt.point(-1, -1)
            onPointChanged: {
                const pos = point.scenePosition
                if (!hovered || (pos.x === lastPosition.x && pos.y === lastPosition.y)) return
                lastPosition = pos
                self.reveal()
            }
        }
        // Keep taps on buttons and the timeline out of the video gesture area.
        Item {
            anchors.fill: parent
            TapHandler {
                enabled: !self.audioOnly
                exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
                onSingleTapped: self.toggleControls()
                onDoubleTapped: point => self.seek(point.position.x > surface.width / 2 ? 10000 : -10000)
            }
        }
        WheelHandler {
            enabled: self.expanded
            onWheel: event => self.adjust(event.angleDelta.y > 0 ? 0.05 : -0.05)
        }
        component Action: ToolButton {
            id: control
            required property string symbol
            required property string hint
            implicitWidth: 42
            implicitHeight: 42
            focusPolicy: Qt.NoFocus
            icon.source: "qrc:/icons/" + symbol + ".svg"
            icon.width: 21
            icon.height: 21
            icon.color: surface.ink
            Accessible.name: hint
            ToolTip.text: hint
            ToolTip.visible: hovered
            ToolTip.delay: 450
            background: Rectangle {
                radius: width / 2
                color: control.hovered ? "#32a8bac6" : "transparent"
            }
        }
        Rectangle {
            visible: self.expanded && (surface.showTools || self.exporting)
            width: parent.width
            height: 72
            gradient: Gradient {
                GradientStop { position: 0; color: "#b8000000" }
                GradientStop { position: 1; color: "transparent" }
            }
            Action {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 12
                symbol: "close"
                hint: qsTr("Exit fullscreen") + "  Esc"
                onClicked: self.controller.close()
            }
            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                Action {
                    visible: !self.transferring
                    symbol: self.audible ? "volume" : "mute"
                    hint: (self.audible ? qsTr("Mute") : qsTr("Unmute")) + "  U"
                    onClicked: self.sound()
                }
                Action { visible: !self.live && !self.transferring; symbol: "save"; hint: qsTr("Save video"); enabled: self.ready; onClicked: self.save() }
                Action { visible: Qt.platform.os === "linux" && !self.live && !self.transferring; symbol: "external"; hint: qsTr("Open in another app") + "  Alt+O"; enabled: self.ready; onClicked: self.openFile() }
                Action {
                    visible: !self.live && !self.transferring
                    readonly property bool shareFile: Qt.platform.os === "linux"
                    symbol: shareFile ? "share" : "attach"
                    hint: shareFile ? qsTr("Share video") + "  Ctrl+Shift+S" : qsTr("Copy video file")
                    enabled: self.ready
                    onClicked: shareFile ? self.openFile(true) : self.share()
                }
                Label {
                    visible: self.transferring
                    text: self.pendingToken ? qsTr("Loading audio · %1%").arg(self.trackPercent) : self.exportLabel
                    color: surface.ink
                    width: Math.min(implicitWidth, Math.max(0, surface.width - 164))
                    elide: Text.ElideRight
                    height: 42
                    verticalAlignment: Text.AlignVCenter
                }
                ToolButton {
                    visible: self.transferring
                    text: qsTr("Cancel")
                    height: 42
                    focusPolicy: Qt.NoFocus
                    Material.foreground: "#79c4f2"
                    ToolTip.text: text + "  Shift+S"
                    ToolTip.visible: hovered
                    onClicked: self.cancelCopy()
                }
                Action { visible: !self.transferring; symbol: "copy"; hint: qsTr("Copy media URL"); onClicked: self.copy() }
            }
        }
        Rectangle {
            visible: !self.audioOnly && surface.showTools
            width: parent.width
            height: 86
            anchors.bottom: parent.bottom
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: "#c8000000" }
            }
        }
        Timer {
            id: bufferDelay
            interval: 350
            running: surface.waiting
        }
        BusyIndicator {
            anchors.centerIn: parent
            running: surface.central && surface.waiting && !bufferDelay.running && !surface.reporting && !toastTimer.running
            visible: running
            Material.accent: "white"
        }
        Row {
            anchors.centerIn: parent
            spacing: Math.min(42, surface.width / 14)
            visible: surface.central && surface.showTools && self.ready && !surface.reporting && !toastTimer.running
                && (!surface.waiting || bufferDelay.running)
            Action {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!self.player?.seekable
                symbol: "rewind10"
                icon.width: 32; icon.height: 32
                hint: qsTr("Back 10 seconds") + "  ←"
                onClicked: self.seek(-10000)
            }
            Action {
                implicitWidth: 62; implicitHeight: 62
                icon.width: 46; icon.height: 46
                symbol: self.paused ? "play" : "pause"
                hint: (self.paused ? qsTr("Play") : qsTr("Pause")) + "  Space"
                onClicked: self.toggle()
            }
            Action {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!self.player?.seekable
                symbol: "ahead10"
                icon.width: 32; icon.height: 32
                hint: qsTr("Forward 10 seconds") + "  →"
                onClicked: self.seek(10000)
            }
        }
        Canvas {
            id: waveformView
            visible: self.audioOnly && self.waveform.length > 0
            x: 20
            y: 8
            width: Math.max(0, parent.width - 40)
            height: 28
            readonly property var samples: self.waveform
            readonly property color ink: theme.light ? "#2479a9" : "#79c4f2"
            onSamplesChanged: requestPaint()
            onInkChanged: requestPaint()
            onWidthChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if (!samples.length) return
                const peak = Math.max(1, ...samples)
                const step = width / samples.length
                const stroke = Math.max(1, step * 0.55)
                ctx.fillStyle = ink
                samples.forEach((value, i) => {
                    const h = Math.max(2, height * (value / peak))
                    ctx.fillRect((i + 0.5) * step - stroke / 2, (height - h) / 2, stroke, h)
                })
            }
        }
        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: self.expanded ? 18 : 8
            anchors.rightMargin: self.expanded ? 18 : self.audioOnly ? 8 : 54
            anchors.bottomMargin: self.audioOnly ? 32 : self.expanded ? 18 : 8
            height: 48
            spacing: 4
            visible: surface.showTools
            Action {
                visible: !surface.central || !self.ready
                readonly property bool canPlay: !self.transport.promoted || self.transport.paused || !!self.transport.error
                symbol: canPlay ? "play" : "pause"
                hint: self.transport.error ? qsTr("Retry") : canPlay ? qsTr("Play") : qsTr("Pause")
                onClicked: self.toggle()
            }
            Text {
                Layout.fillWidth: true
                visible: !!self.transport.error
                text: self.transport.error
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: surface.ink
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: !self.audioOnly && !self.transport.error && !self.transport.ready
                indeterminate: !!self.transport.token && !self.transport.fraction
                value: self.transport.fraction
                Material.accent: "#79c4f2"
            }
            Label {
                Layout.fillWidth: true
                visible: self.transport.ready && self.transport.segmented && !self.transport.recordingDuration && !self.transport.error
                text: self.transport.live ? qsTr("Live") : self.time(self.transport.position)
                color: surface.ink
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Slider {
                id: timeline
                Layout.fillWidth: true
                Layout.minimumWidth: 32
                visible: (self.audioOnly || self.transport.ready) && !self.transport.error && (!self.transport.segmented || self.transport.recordingDuration > 0)
                enabled: self.transport.ready && !!self.transport.player?.seekable
                Material.accent: waveformView.ink
                from: 0
                to: self.transport.player?.duration || self.durationMs || 1
                value: Math.min(to, self.transport.position)
                live: !self.audioOnly && !self.transport.recordingDuration
                onMoved: if (live || !pressed) self.transport.seekTo(value)
                onPressedChanged: if (!pressed && !live && enabled) self.transport.seekTo(value)
                Accessible.name: qsTr("Seek")
            }
            Text {
                color: surface.ink
                visible: !self.audioOnly && !self.title && (!self.transport.segmented || self.transport.recordingDuration > 0) && self.transport.ready && !self.transport.error && surface.width > 330
                text: self.time(timeline.pressed ? timeline.position * timeline.to : self.transport.position)
                    + " / " + self.time(self.transport.player?.duration || 0)
                font.pixelSize: 12
            }
            Action {
                visible: surface.hasTracks
                symbol: "subtitles"
                icon.color: self.subtitleTrack >= 0 ? "#79c4f2" : surface.ink
                hint: qsTr("Subtitles") + "  Shift+C"
                onClicked: self.controller.chooseVideoOption("subtitles")
            }
            Action {
                visible: self.expanded && self.ready && self.audioTracks.length > 1
                symbol: "settings"
                hint: qsTr("Audio track") + "  A"
                onClicked: self.controller.chooseVideoOption("audio")
            }
            ToolButton {
                text: self.transport.rate + "×"
                visible: !self.audioOnly && self.transport.ready && !self.transport.error && surface.width > 285
                Material.foreground: surface.ink
                font.capitalization: Font.MixedCase
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Playback speed")
                onClicked: self.expanded ? self.controller.chooseVideoOption("speed") : self.transport.nextRate()
            }
            Action {
                visible: !self.expanded && !self.audioOnly && surface.height < 104
                symbol: self.audible ? "volume" : "mute"
                hint: self.audible ? qsTr("Mute") : qsTr("Unmute")
                onClicked: self.sound()
            }
            AudioSpeed {
                visible: self.audioOnly
                controller: self.controller
            }
        }
        // Keep both targets stationary when the timeline fades or the pointer moves.
        component CornerAction: Action {
            visible: !self.expanded && !self.audioOnly
            anchors.right: parent.right
            anchors.rightMargin: 8
            background: Rectangle {
                radius: width / 2
                color: parent.hovered ? "#a610171c" : "#5210171c"
            }
        }
        CornerAction {
            anchors.top: parent.top
            anchors.topMargin: 8
            visible: !self.expanded && !self.audioOnly && surface.height >= 104
            symbol: self.audible ? "volume" : "mute"
            hint: self.audible ? qsTr("Mute") : qsTr("Unmute")
            onClicked: self.sound()
        }
        CornerAction {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 11
            symbol: "fullscreen"
            hint: qsTr("Fullscreen")
            onClicked: self.controller.expand(self)
        }
        RowLayout {
            visible: self.audioOnly
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.bottomMargin: 6
            height: 26
            spacing: 6
            Action {
                visible: self.transport.ready
                Layout.preferredHeight: 26
                Layout.preferredWidth: 28
                icon.width: 16
                icon.height: 16
                symbol: self.transport.audible ? "volume" : "mute"
                hint: self.transport.audible ? qsTr("Mute") : qsTr("Unmute")
                onClicked: self.sound()
            }
            Action {
                visible: self.transport.ready && !self.transport.live
                Layout.preferredHeight: 26
                Layout.preferredWidth: 28
                icon.width: 16
                icon.height: 16
                symbol: self.transport.exporting ? "close" : "save"
                hint: self.transport.exporting ? qsTr("Cancel") : qsTr("Save audio")
                onClicked: self.transport.exporting ? self.transport.cancelCopy() : self.transport.save()
            }
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: self.transport.exporting ? self.transport.exportLabel : self.byline
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: surface.ink
                opacity: 0.8
            }
            BusyIndicator {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                running: parent.visible && !!self.transport.token
                    && (!self.transport.ready || !!self.transport.player?.buffering)
                    && !self.transport.error && !self.transport.paused
                visible: running
            }
            Label {
                readonly property int total: self.transport.player?.duration || self.durationMs
                readonly property int elapsed: timeline.pressed ? Math.round(timeline.position * timeline.to)
                    : self.transport.position
                text: self.time(elapsed) + (total > 0 ? " / " + self.time(total) : "")
                font.pixelSize: 12
                color: surface.ink
                opacity: 0.8
            }
        }
        Label {
            id: toast
            visible: toastTimer.running && !surface.reporting
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 32)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: self.audioOnly ? 2 : 3
            elide: Text.ElideMiddle
            textFormat: Text.PlainText
            color: "white"
            padding: 10
            background: Rectangle { color: "#b8000000"; radius: 12 }
        }
        MediaCorners {
            visible: !self.expanded && !self.audioOnly
            surround: self.surround
        }
    }
}
