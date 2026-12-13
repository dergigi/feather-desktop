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
    property real rate: 1
    property bool paused: false
    property bool watched: false
    property bool controls: true
    property real ratio: 16 / 9
    property bool initialized: false
    visible: !!sourceUrl
    height: visible ? (audioOnly ? 64 : width / ratio) : 0

    function begin(history) {
        if (token) return
        paused = !!history?.paused
        rate = history?.rate || 1
        level = history?.volume ?? 1
        position = history?.position || 0
        watched = false
        error = ""
        fraction = 0
        if (history?.audible && !controller.audible) controller.listen(self)
        token = streamCache.acquire(controller.identity, sourceUrl)
        reveal()
    }
    function stop() {
        if (!token) return
        controller.remember(self)
        if (audible) controller.audible = null
        const lease = token
        token = 0
        movie.active = false
        file = ""
        error = ""
        streamCache.release(lease)
    }
    function pause() {
        paused = true
        player?.pause()
        reveal()
    }
    function toggle() {
        if (error) stop()
        if (!token) {
            controller.start(self)
            paused = false
            if (audioOnly) controller.listen(self)
        } else if (paused) {
            paused = false
            if (audioOnly) controller.listen(self)
            if (ready) player.play()
        } else pause()
        watched = true
        reveal()
    }
    function reveal() {
        controls = true
        fade.restart()
    }
    function sound() {
        if (!token) toggle()
        if (audible) controller.audible = null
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
    function seek(ms) {
        if (player?.seekable) {
            player.seek(position + ms)
            feedback(ms > 0 ? "+10 s" : "−10 s")
        }
    }
    function nextRate() {
        const speeds = [0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3]
        rate = speeds[(speeds.indexOf(rate) + 1) % speeds.length]
        reveal()
    }
    function time(ms) {
        const sec = Math.max(0, Math.floor(ms / 1000))
        return Math.floor(sec / 60) + ":" + String(sec % 60).padStart(2, "0")
    }
    function save() {
        if (file.toString()) streamCache.save(token, audioOnly)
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
        if (sourceUrl) controller.registerClip(self)
    }
    Component.onDestruction: if (controller && sourceUrl) controller.forget(self)
    onSourceUrlChanged: {
        if (!initialized) return
        watched = false
        controller.forget(self)
        ratio = 16 / 9
        if (sourceUrl) controller.registerClip(self)
    }
    onHeightChanged: if (initialized && controller && sourceUrl) controller.plan()
    Connections {
        target: streamCache
        enabled: !!self.token
        function onAvailable(id, local, message) {
            if (id !== self.token) return
            self.error = message
            if (message) return
            self.file = local
            movie.active = true
        }
        function onProgress(id, progress) {
            if (id === self.token) self.fraction = progress
        }
        function onExported(id, path) {
            if (id === self.token) self.feedback(path || qsTr("Could not save clip"))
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
        readonly property bool showTools: self.audioOnly || self.controls || self.paused || !self.ready || !!self.error || timeline.pressed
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
                if (self.player && self.player.ratio > 0)
                    self.ratio = Math.max(0.2, Math.min(4, self.player.ratio))
            }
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
                Action { symbol: "save"; hint: qsTr("Save video"); enabled: self.ready; onClicked: self.save() }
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
                symbol: !self.token || self.paused || self.error ? "play" : "pause"
                hint: self.error ? qsTr("Retry") : self.paused || !self.token ? qsTr("Play") : qsTr("Pause")
                onClicked: self.toggle()
            }
            Text {
                Layout.fillWidth: true
                visible: !!self.error
                text: self.error
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: surface.ink
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: !self.error && !self.ready
                indeterminate: !!self.token && !self.fraction
                value: self.fraction
                Material.accent: "#79c4f2"
            }
            Slider {
                id: timeline
                Layout.fillWidth: true
                Layout.minimumWidth: 32
                visible: self.ready && !self.error
                enabled: !!self.player?.seekable
                Material.accent: "#79c4f2"
                from: 0
                to: self.player?.duration || 1
                value: self.position
                onMoved: { self.player.seek(value); self.reveal() }
                Accessible.name: qsTr("Seek")
            }
            Text {
                color: surface.ink
                visible: self.ready && !self.error && surface.width > 330
                text: self.time(self.position) + " / " + self.time(self.player?.duration || 0)
                font.pixelSize: 12
            }
            ToolButton {
                text: self.rate + "×"
                visible: self.ready && !self.error && surface.width > 285
                Material.foreground: surface.ink
                font.capitalization: Font.MixedCase
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Playback speed")
                onClicked: self.nextRate()
            }
            Action {
                symbol: self.audible ? "volume" : "mute"
                hint: self.audible ? qsTr("Mute") : qsTr("Unmute")
                visible: !self.audioOnly || self.ready
                onClicked: self.sound()
            }
            Action {
                symbol: self.audioOnly ? "save" : "fullscreen"
                hint: self.audioOnly ? qsTr("Save audio") : qsTr("Fullscreen")
                visible: !self.expanded && (!self.audioOnly || self.ready)
                onClicked: self.audioOnly ? self.save() : self.controller.expand(self)
            }
        }
        Label {
            id: toast
            visible: toastTimer.running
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
