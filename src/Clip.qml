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
    property string noteId: ""
    property string avatar: ""
    property string leasedUrl: ""
    property bool hls: false
    property bool segmented: false
    property bool live: false
    property bool promoted: false
    property bool restoreSound: false
    property string title: ""
    property string artist: ""
    property bool persistent: false
    // Inline audio controls follow the window's player. The delegate can be
    // recycled without owning or releasing that player's download or decoder.
    readonly property var transport: audioOnly && !persistent && sourceUrl
        && controller?.audioStream?.sourceUrl === sourceUrl ? controller.audioStream : self
    readonly property bool expanded: controller && controller.pinned === self
    readonly property bool audible: controller && controller.audible === self
    readonly property var player: movie.item
    readonly property bool ready: !!player && player.loaded
    property int token: 0
    property url file
    property string error: ""
    property real fraction: 0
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
    height: visible ? (audioOnly ? 64 : width / ratio) : 0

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
        restoreSound = !!history?.audible
        leasedUrl = sourceUrl
        token = streamCache.acquire(controller.identity, leasedUrl)
        reveal()
    }
    // Loading a paused neighbor must not claim sound or overwrite a resume point.
    function promote() {
        if (!token || promoted) return
        promoted = true
        if (!paused) resume()
    }
    function resume() {
        if (audioOnly || (restoreSound && !controller.audible)) controller.listen(self)
        restoreSound = false
        if (player?.started) player.play()
    }
    function stop(clearError = true) {
        if (!token) return
        controller.remember(self)
        if (audible) controller.audible = null
        const lease = token
        token = 0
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
        feedback(Math.round(level * 100) + "%")
    }
    function seekTo(ms) {
        if (!player?.seekable) return
        position = Math.round(Math.max(0, Math.min(ms, player.duration)))
        player.seek(position)
        if (controller.sessionClip === self) controller.session?.seeked(position)
        reveal()
    }
    function seek(ms) {
        if (!player?.seekable) return
        seekTo(position + ms)
        feedback((ms > 0 ? "+" : "−") + Math.abs(ms) / 1000 + " s")
    }
    function nextSubtitle() {
        if (!surface.hasTracks) return
        const tracks = player.subtitleTracks
        const index = player.subtitleTrack + 1
        player.subtitleTrack = index < tracks.length ? index : -1
        feedback(player.subtitleTrack < 0 ? qsTr("Subtitles off")
            : qsTr("Subtitles · %1").arg(tracks[player.subtitleTrack]))
    }
    function dim(amount) { surface.gestures?.adjustBrightness(amount) }
    function nextRate() {
        videoRate = controller.nextSpeed(videoRate)
        reveal()
    }
    function time(ms) {
        const sec = Math.max(0, Math.floor(ms / 1000))
        return Math.floor(sec / 60) + ":" + String(sec % 60).padStart(2, "0")
    }
    function save() {
        if (live) { feedback(qsTr("Live streams can’t be saved")); return }
        if (ready && token) streamCache.save(token, audioOnly)
    }
    function share() {
        if (live) { copy(); return }
        if (expanded && ready) streamCache.share(token)
    }
    function copy() {
        streamCache.copy(sourceUrl)
        feedback(qsTr("Copied"))
    }
    function feedback(value) {
        toast.text = value
        toastTimer.restart()
        reveal()
    }
    Component.onCompleted: {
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
    onHeightChanged: if (initialized && !persistent && controller && sourceUrl) controller.plan()
    Connections {
        target: streamCache
        enabled: !!self.token
        function onSegmented(id, live) {
            if (id !== self.token) return
            self.segmented = true
            self.live = live
            if (live) self.position = 0
        }
        function onAvailable(id, local, message) {
            if (id !== self.token) return
            self.error = message
            if (message) return
            // The final cache file is seekable. Reopen at the position we
            // reached while playing the first segments over a sequential device.
            if (self.segmented && local.toString()) {
                movie.active = false
                self.segmented = false
            }
            self.file = local
            movie.active = true
        }
        function onProgress(id, progress) {
            if (id === self.token) self.fraction = progress
        }
    }
    Connections {
        target: streamCache
        enabled: !!self.transport.token
        function onShared(id, success) {
            if (id === self.token) self.feedback(success ? qsTr("Video file copied") : qsTr("Could not copy video file"))
        }
        function onExported(id, path) {
            if (id === self.transport.token) self.feedback(path || qsTr("Could not save clip"))
        }
    }
    Timer { id: fade; interval: 2600; onTriggered: self.controls = false }
    Timer { id: toastTimer; interval: 2400 }
    Rectangle {
        id: surface
        parent: self.expanded ? self.controller.stage : self
        anchors.fill: parent
        color: self.audioOnly ? (theme.light ? "#e1f2fc" : "#203846") : "#10171c"
        radius: self.expanded ? 0 : 14
        clip: true
        readonly property color ink: self.audioOnly && theme.light ? "#293945" : "#e5edf2"
        readonly property var gestures: gestureLoader.item
        readonly property bool showTools: !surface.gestures?.dragging && (self.audioOnly || self.controls
            || self.paused || !self.promoted || !self.ready || !!self.error || timeline.pressed)
        readonly property bool hasTracks: self.expanded && self.ready && !!self.player?.subtitleTracks.length
        Image {
            anchors.fill: parent
            visible: !self.ready && !self.audioOnly
            source: visible ? self.poster : ""
            asynchronous: true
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
        Loader {
            id: gestureLoader
            anchors.fill: parent
            active: self.expanded
            sourceComponent: VideoGestures { ownerClip: self }
        }
        HoverHandler {
            onPointChanged: self.reveal()
        }
        TapHandler {
            enabled: !self.audioOnly
            onTapped: self.reveal()
            onDoubleTapped: point => self.seek(point.position.x > surface.width / 2 ? 10000 : -10000)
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
            visible: self.expanded && surface.showTools
            width: parent.width
            height: 72
            gradient: Gradient {
                GradientStop { position: 0; color: "#b8000000" }
                GradientStop { position: 1; color: "transparent" }
            }
            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                Action {
                    visible: surface.hasTracks
                    symbol: "subtitles"
                    icon.color: self.player?.subtitleTrack >= 0 ? "#79c4f2" : surface.ink
                    hint: qsTr("Cycle subtitles") + "  C"
                    onClicked: self.nextSubtitle()
                }
                Action { visible: !self.live; symbol: "save"; hint: qsTr("Save video"); enabled: self.ready; onClicked: self.save() }
                Action { visible: !self.live; symbol: "attach"; hint: qsTr("Copy video file"); enabled: self.ready; onClicked: self.share() }
                Action { symbol: "copy"; hint: qsTr("Copy media URL"); onClicked: self.copy() }
                Action { symbol: "close"; hint: qsTr("Exit fullscreen"); onClicked: self.controller.close() }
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
        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: self.expanded ? 18 : 8
            height: 48
            spacing: 4
            visible: surface.showTools
            Action {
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
                visible: !self.transport.error && !self.transport.ready
                indeterminate: !!self.transport.token && !self.transport.fraction
                value: self.transport.fraction
                Material.accent: "#79c4f2"
            }
            Label {
                Layout.fillWidth: true
                visible: self.transport.ready && self.transport.segmented && !self.transport.error
                text: self.transport.live ? qsTr("Live") : self.time(self.transport.position)
                color: surface.ink
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Slider {
                id: timeline
                Layout.fillWidth: true
                Layout.minimumWidth: 32
                visible: self.transport.ready && !self.transport.error && !self.transport.segmented
                enabled: !!self.transport.player?.seekable
                Material.accent: "#79c4f2"
                from: 0
                to: self.transport.player?.duration || 1
                value: self.transport.position
                onMoved: self.transport.seekTo(value)
                Accessible.name: qsTr("Seek")
            }
            Text {
                color: surface.ink
                visible: !self.title && !self.transport.segmented && self.transport.ready && !self.transport.error && surface.width > 330
                text: self.time(self.transport.position) + " / " + self.time(self.transport.player?.duration || 0)
                font.pixelSize: 12
            }
            ToolButton {
                text: self.transport.rate + "×"
                visible: !self.audioOnly && self.transport.ready && !self.transport.error && surface.width > 285
                Material.foreground: surface.ink
                font.capitalization: Font.MixedCase
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Playback speed")
                onClicked: self.transport.nextRate()
            }
            AudioSpeed {
                visible: self.audioOnly
                controller: self.controller
            }
            Action {
                symbol: self.transport.audible ? "volume" : "mute"
                hint: self.transport.audible ? qsTr("Mute") : qsTr("Unmute")
                visible: !self.audioOnly || self.transport.ready
                onClicked: self.sound()
            }
            Action {
                symbol: self.audioOnly ? "save" : "fullscreen"
                hint: self.audioOnly ? qsTr("Save audio") : qsTr("Fullscreen")
                visible: !self.expanded && (!self.audioOnly || self.transport.ready)
                onClicked: self.audioOnly ? self.transport.save() : self.controller.expand(self)
            }
        }
        Label {
            id: toast
            visible: toastTimer.running && !surface.gestures?.dragging
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 32)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            textFormat: Text.PlainText
            color: "white"
            padding: 10
            background: Rectangle { color: "#b8000000"; radius: 12 }
        }
    }
}
