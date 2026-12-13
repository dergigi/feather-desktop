pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: manager
    required property ListView viewport
    onViewportChanged: Qt.callLater(plan)
    required property real cover
    required property real bottomInset
    readonly property real dockInset: dock.visible ? dock.height + 16 : 0
    onCoverChanged: if (viewport) plan()
    required property bool suspended
    required property bool pickingApp
    signal openFile(bool asShare)
    required property Account signerAccount
    readonly property string audioId: audio.token ? audio.noteId : ""
    onAudioIdChanged: backend.watchAudio(audioId)
    readonly property var audioSource: audioId && backend.profile.audioSource?.id === audioId
        && backend.profile.self?.author === identity ? backend.profile.audioSource : null
    readonly property bool heartPending: !!audioSource && signerAccount.pending("reaction", audioId)
    readonly property bool canHeart: !!audioSource && !audioSource.heartSent && !heartPending
        && !signerAccount.active && !signerAccount.busy && !fullscreen && !choosingSpeed && !pickingApp
        && (available || (mini.active && mini.visible && sessionClip === audio && !!identity && !suspended))
    function sendHeart() {
        // This is an add-only player action. Never undo another emoji.
        if (canHeart) signerAccount.submitSocial(Object.assign({}, audioSource, {title: audio.title}), "react", "🧡")
    }
    required property string identity
    required property bool linkPreviews
    onLinkPreviewsChanged: {
        if (!linkPreviews) backend.forgetMedia()
        if (viewport) warm()
    }
    signal openSource(string id)
    signal speedChanged(string message)
    readonly property var speeds: [0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3]
    property real audioRate: 1
    function nextSpeed(rate) {
        return speeds.find(speed => speed > rate) ?? speeds[0]
    }
    readonly property bool choosingSpeed: speedMenu.visible
    function openSpeeds(button) {
        const point = button.mapToItem(speedMenu.parent, button.width, button.height)
        speedMenu.popup(point.x - speedMenu.width, point.y)
    }
    Menu {
        id: speedMenu
        parent: dock.parent
        width: 132
        margins: 8
        modal: true
        dim: false
        background: Rectangle {
            radius: 16
            color: theme.light ? "#f0f9ff" : "#172d3a"
            border.color: theme.light ? "#c9e2f0" : "#34505e"
        }
        onOpened: currentIndex = manager.speeds.indexOf(manager.audioRate)
        Repeater {
            model: manager.speeds
            delegate: MenuItem {
                id: choice
                required property real modelData
                text: modelData + "×"
                height: 42
                Accessible.checkable: true
                Accessible.checked: modelData === manager.audioRate
                contentItem: Text {
                    leftPadding: 8
                    text: choice.text
                    color: theme.light ? "#293945" : "#e5edf2"
                    verticalAlignment: Text.AlignVCenter
                }
                ControlsImpl.IconImage {
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    visible: choice.Accessible.checked
                    source: "qrc:/icons/check.svg"
                    sourceSize: Qt.size(20, 20)
                    color: theme.light ? "#2479a9" : "#79c4f2"
                }
                onTriggered: manager.audioRate = modelData
            }
        }
    }
    property var clips: []
    property var pinned: null
    property var audible: null
    property var histories: []
    property var planned: []
    property var failures: []
    readonly property bool fullscreen: !!pinned
    readonly property bool keepScreenOn: fullscreen && screen.visible && available && !pickingApp
        && manager.Window.window.visibility === Window.FullScreen && !!pinned.token && !pinned.error
        && !pinned.paused && !!pinned.player?.playing && pinned.player.loaded
    onKeepScreenOnChanged: displayIdle.setPlaying(manager.Window.window, keepScreenOn)
    readonly property Item stage: screen.contentItem
    readonly property bool compactActive: mini.visible && mini.active
    readonly property bool available: !!identity && !suspended && manager.Window.active && !compactActive
    readonly property var current: {
        if (pinned) return pinned
        let closest = null
        let best = Infinity
        for (const clip of clips) {
            if (!clip?.selected) continue
            const offset = distance(clip)
            if (offset >= 0 && offset < best) {
                closest = clip
                best = offset
            }
        }
        return closest || (audio.token ? audio : null)
    }
    property int oldVisibility: Window.Windowed
    readonly property var audioStream: audio
    property bool inlineAudio: false
    readonly property var session: typeof mediaSession === "undefined" ? null : mediaSession
    readonly property var sessionClip: !identity ? null : pinned?.token && !pinned.error ? pinned
        : audible?.token && !audible.error ? audible : audio.token && !audio.error ? audio : null

    // Keep a single audio decoder and lease outside the lifetime of list delegates.
    Clip {
        id: audio
        persistent: true
        controller: manager
        sourceUrl: ""
        audioOnly: true
        selected: false
        poster: ""
        width: 360
        visible: false
    }
    function toggleAudio(clip) {
        if (!available || !clip.sourceUrl) return
        if (audio.sourceUrl !== clip.sourceUrl || audio.noteId !== clip.noteId) {
            stopAudio()
            audio.sourceUrl = clip.sourceUrl
        }
        audio.title = clip.title || qsTr("Audio")
        audio.artist = clip.artist
        audio.poster = clip.poster
        audio.avatar = clip.avatar
        audio.durationMs = clip.durationMs
        audio.noteId = clip.noteId
        audio.toggle()
        plan()
    }
    function stopAudio() {
        audio.stop()
        audio.sourceUrl = ""
        audio.noteId = ""
        audio.title = ""
        audio.artist = ""
        audio.poster = ""
        audio.avatar = ""
        audio.durationMs = 0
        audio.position = 0
        plan()
    }
    function openTrack(clip) {
        if (clip?.noteId && identity && !suspended) {
            const id = clip.noteId
            if (pinned) close()
            openSource(id)
        }
    }

    // MPRIS can be read by other local applications. Use a short-lived token,
    // never a stream URL, cache filename, user key or private note body.
    function caption(text, fallback) {
        return !text || /:\/\/|nostr:|blossom:|nsec1/i.test(text) ? fallback : text.replace(/\s+/g, " ").slice(0, 200)
    }
    function artwork() {
        const clip = sessionClip
        if (!session || !clip) return
        session.artwork(String(clip.token), identity, clip.leasedUrl, clip.poster,
                        clip.audioOnly ? null : clip.player?.videoSink || null, clip.avatar, theme.light)
    }
    function publish() {
        if (!session) return
        const clip = sessionClip
        if (!clip) { session.clear(); return }
        session.update(String(clip.token), caption(clip.title, clip.audioOnly ? qsTr("Audio") : qsTr("Video")),
                       caption(clip.artist, "Feather"), clip.player?.duration || clip.durationMs, clip.position,
                       !!clip.player?.playing, !!clip.player?.seekable, clip.rate, clip.audible ? clip.level : 0)
    }
    onSessionClipChanged: { publish(); artwork() }
    Connections {
        target: theme
        function onChanged() { manager.artwork() }
    }
    Connections {
        target: manager.sessionClip?.player || null
        function onPlayingChanged() { Qt.callLater(manager.publish) }
        function onDurationChanged() { Qt.callLater(manager.publish) }
        function onSeekableChanged() { Qt.callLater(manager.publish) }
    }
    Connections {
        target: manager.sessionClip
        function onTokenChanged() { Qt.callLater(manager.publish) }
        function onPlayerChanged() { Qt.callLater(manager.artwork) }
        function onPosterChanged() { Qt.callLater(manager.artwork) }
        function onAvatarChanged() { Qt.callLater(manager.artwork) }
        function onArtistChanged() { Qt.callLater(manager.publish) }
        function onTitleChanged() { Qt.callLater(manager.publish) }
        function onReadyChanged() { Qt.callLater(manager.artwork) }
        function onRateChanged() { Qt.callLater(manager.publish) }
        function onLevelChanged() { Qt.callLater(manager.publish) }
        function onAudibleChanged() { Qt.callLater(manager.publish) }
    }
    Timer {
        running: !!manager.session && !!manager.sessionClip?.player?.playing
        repeat: true
        interval: 500
        onTriggered: manager.publish()
    }
    Connections {
        target: manager.session
        function onPlayRequested() {
            if (manager.sessionClip?.paused) manager.sessionClip.toggle()
        }
        function onPauseRequested() { manager.sessionClip?.pause() }
        function onToggleRequested() { manager.sessionClip?.toggle() }
        function onStopRequested() {
            const clip = manager.sessionClip
            if (!clip) return
            if (clip === audio) manager.stopAudio()
            else {
                clip.pause()
                if (clip.audible) manager.audible = null
                if (manager.pinned) manager.close()
            }
        }
        function onSeekRequested(positionMs) { manager.sessionClip?.seekTo(positionMs) }
        function onRateRequested(rate) {
            const clip = manager.sessionClip
            if (clip?.audioOnly) manager.audioRate = rate
            else if (clip) clip.videoRate = rate
        }
        function onVolumeRequested(volume) {
            const clip = manager.sessionClip
            if (!clip) return
            clip.level = Math.max(0, Math.min(1, volume))
            if (clip.level > 0) manager.listen(clip)
            else if (clip.audible) manager.audible = null
        }
        function onRaiseRequested() { manager.raiseSource() }
        function onControlsRequested() { mini.present() }
        function onSkipRequested(forward) { manager.skip(forward) }
        function onCycleSpeedRequested() { manager.cycleRate() }
    }

    function raiseSource() {
        const window = manager.Window.window
        if (window.visibility === Window.Minimized) window.showNormal()
        window.requestActivate()
        openTrack(sessionClip)
    }
    function skip(forward) {
        const clip = sessionClip
        if (clip?.player?.seekable) clip.seek(forward ? (clip.audioOnly ? 30000 : 10000) : -10000)
    }
    function cycleRate() {
        const clip = sessionClip
        if (!clip) return
        if (clip.audioOnly) audioRate = nextSpeed(audioRate)
        else clip.nextRate()
    }
    MiniPlayer { id: mini; controller: manager }
    Shortcut {
        sequence: "Ctrl+Shift+M"
        enabled: manager.available && !manager.fullscreen && !!manager.sessionClip
        autoRepeat: false
        onActivated: mini.present()
    }

    function remember(clip) {
        if (!clip.token || !identity || !clip.watched) return
        const url = clip.leasedUrl
        const state = { url: url, audioOnly: clip.audioOnly, position: clip.position, paused: clip.paused,
                        rate: clip.rate, volume: clip.level, audible: audible === clip }
        histories = histories.filter(h => h.url !== url || h.audioOnly !== clip.audioOnly).slice(-63).concat([state])
    }
    function registerClip(clip) {
        if (!clips.includes(clip)) clips = clips.concat([clip])
        plan()
    }
    function forget(clip) {
        if (pinned === clip) close()
        clip.stop()
        clips = clips.filter(c => c && c !== clip)
        plan()
    }
    function distance(clip) {
        if (!clip.visible || !clip.height || !viewport || !viewport.visible) return -1
        const point = clip.mapToItem(viewport, 0, 0)
        const edge = cover
        if (point.x >= viewport.width || point.x + clip.width <= 0 ||
            point.y >= viewport.height || point.y + clip.height <= edge) return -1
        return Math.abs(point.y + (clip.height - viewport.height - edge) / 2)
    }
    function listen(clip) {
        if (audible && audible.audioOnly && audible !== clip) audible.pause()
        audible = clip
    }
    function prepare(clip) {
        if (!clip.token) clip.begin(histories.find(h => h.url === clip.sourceUrl && h.audioOnly === clip.audioOnly))
    }
    function start(clip) {
        if (!available || !clip.sourceUrl) return
        if (!clip.token) {
            const others = clips.filter(c => c && c.token && c !== clip)
            if (others.length + (audio.token && clip !== audio ? 1 : 0) >= 3) {
                others.sort((a, b) => distance(b) - distance(a))
                const last = others.find(c => !c.promoted) || others.find(c => c !== audible) || others[0]
                last.stop()
            }
            prepare(clip)
        }
        clip.promote()
    }
    function failed(clip) {
        const url = clip.leasedUrl
        if (!url || clip.audioOnly) return
        failures = failures.filter(f => f.url !== url).slice(-63).concat([{url, until: Date.now() + 30000}])
        // Release a failed decoder outside its error callback. Leave the
        // inline retry control available during the automatic cooldown.
        Qt.callLater(() => {
            if (clip && clip.leasedUrl === url && clip.error) {
                if (pinned === clip) close()
                clip.stop(false)
            }
            plan()
        })
    }
    property var warming: []
    function warm() {
        const next = []
        if (available && !pinned && viewport?.visible && viewport.count) {
            const top = viewport.indexAt(10, viewport.contentY + cover + 1)
            const bottom = viewport.indexAt(10, viewport.contentY + viewport.height - 1)
            // A tall profile header can occupy the whole viewport.
            const first = top < 0 && bottom < 0 ? -1 : Math.max(0, top)
            const last = bottom < 0 ? viewport.count - 1 : bottom
            backend.prefetchImages(first, last, linkPreviews)
            const visible = clips.filter(c => c && !c.audioOnly && !c.hls && distance(c) >= 0)
            const active = clips.filter(c => c?.token).map(c => c.leasedUrl)
            const candidates = visible.map(c => c.sourceUrl).concat(backend.videoWindow(first, last))
            for (const url of candidates) {
                if (!url || next.includes(url) || active.includes(url)
                    || failures.some(f => f.url === url && f.until > Date.now())) continue
                next.push(url)
                if (next.length === 3) break
            }
        } else backend.prefetchImages(-1, -1, false)
        if (next.length === warming.length && next.every((url, i) => warming[i] === url)) return
        warming = next
        streamCache.prefetch(identity, next)
    }
    Timer { id: lookAhead; interval: 80; onTriggered: manager.warm() }
    Connections {
        target: backend.currentColumn
        function onUpdated() { manager.plan() }
        function onDataChanged() { if (manager.available && !manager.pinned && !lookAhead.running) lookAhead.start() }
    }
    function plan() {
        if (available && !pinned) {
            if (!lookAhead.running) lookAhead.start()
        } else {
            lookAhead.stop()
            warm()
        }
        inlineAudio = !!audio?.token && clips.some(c => c && c.audioOnly
            && c.sourceUrl === audio.sourceUrl && c.noteId === audio.noteId && distance(c) >= 0)
        // Keep only the selected media session when another window takes focus.
        const background = !available && !suspended && identity ? sessionClip : null
        for (const clip of clips) {
            if (!clip || !clip.token) continue
            if ((!available && clip !== background) || (pinned ? clip !== pinned : distance(clip) < 0))
                clip.stop()
        }
        if (!available || pinned) {
            planned = []
            settle.stop()
            if (available && pinned) start(pinned)
            return
        }
        const now = Date.now()
        const visible = clips.filter(c => c && !c.audioOnly && c.sourceUrl && distance(c) >= 0
            && ((!c.error && c.token) || !failures.some(f => f.url === c.sourceUrl && f.until > now)))
        visible.sort((a, b) => distance(a) - distance(b))
        const keep = visible.filter(c => c.promoted)
        const wanted = keep.concat(visible.filter(c => !c.promoted)).slice(0, audio.token ? 2 : 3)
        const center = visible.find(c => wanted.includes(c))
        const next = center ? [center].concat(wanted.filter(c => c !== center)) : []
        if (next.length === planned.length && next.every((c, i) => planned[i] === c)
            && (settle.running || next.every(c => c.token && !c.error))) return
        planned = next
        // Scrolling one pixel with the same candidates should not delay startup.
        settle.restart()
    }
    function activate() {
        if (!available || pinned) return
        for (const clip of clips) {
            if (clip?.token && !planned.includes(clip)) clip.stop()
        }
        for (const clip of planned) {
            if (!clip || distance(clip) < 0) continue
            if (clip.error) clip.stop()
            prepare(clip)
        }
        planned[0]?.promote()
        warm()
    }
    function expand(clip) {
        if (clip.audioOnly || !available) return
        if (pinned) { close(); return }
        if (audio.token && !audio.paused) audio.pause()
        pinned = clip
        oldVisibility = manager.Window.window.visibility
        screen.open()
        manager.Window.window.showFullScreen()
        start(clip)
        clip.reveal()
    }
    function chooseVideoOption(category) { videoChoices.show(category) }
    VideoChoices {
        id: videoChoices
        parent: screen.contentItem
        ownerClip: manager.pinned
        speeds: manager.speeds
    }
    function close() {
        speedMenu.close()
        if (!pinned) return
        videoChoices.close()
        pinned.cancelTrack()
        if (pinned.token) streamCache.cancelExport(pinned.token)
        screen.close()
        manager.Window.window.visibility = oldVisibility
        pinned = null
    }
    onPinnedChanged: plan()
    onAvailableChanged: plan()
    onSuspendedChanged: if (!available) Qt.callLater(plan)
    onIdentityChanged: {
        speedMenu.close()
        warming = []
        streamCache.prefetch("", [])
        if (audio?.sourceUrl) stopAudio()
        for (const clip of clips) if (clip) clip.stop()
        audioRate = 1
        histories = []
        failures = []
        planned = []
        if (pinned) close()
        plan()
    }
    Timer { id: settle; interval: 120; onTriggered: manager.activate() }
    Connections {
        target: manager.viewport
        function onContentYChanged() { manager.plan() }
        function onHeightChanged() { manager.plan() }
        function onWidthChanged() { manager.plan() }
        function onVisibleChanged() { manager.plan() }
        function onContentHeightChanged() { manager.plan() }
    }
    Rectangle {
        id: dock
        parent: manager.Window.window?.contentItem || manager
        z: 5
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: manager.bottomInset + 16
        // The compose button shares this row only on detail pages.
        width: Math.min(486, parent.width - (manager.bottomInset ? 32 : 96))
        anchors.horizontalCenterOffset: manager.bottomInset ? 0 : Math.min(0, (parent.width - width) / 2 - 80)
        height: 56
        radius: 28
        color: theme.light ? "#e1f2fc" : "#203846"
        readonly property color ink: theme.light ? "#293945" : "#e5edf2"
        visible: !!audio.token && !manager.inlineAudio && !manager.suspended && !manager.fullscreen
        component DockAction: ToolButton {
            required property string glyph
            required property string label
            Layout.preferredWidth: 42
            Layout.preferredHeight: 44
            focusPolicy: Qt.NoFocus
            icon.source: "qrc:/icons/" + glyph + ".svg"
            icon.color: dock.ink
            icon.width: 20
            icon.height: 20
            Accessible.name: label
            ToolTip.visible: hovered
            ToolTip.delay: 350
            ToolTip.text: label
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 0
            DockAction {
                glyph: !audio.paused && !audio.error ? "pause" : "play"
                label: audio.error ? qsTr("Retry") : audio.paused ? qsTr("Play") : qsTr("Pause")
                onClicked: audio.toggle()
            }
            ItemDelegate {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 48
                padding: 4
                focusPolicy: Qt.NoFocus
                Accessible.name: audio.title
                contentItem: Column {
                    spacing: 3
                    Text {
                        width: parent.width
                        text: audio.error || audio.title
                        textFormat: Text.PlainText
                        color: dock.ink
                        elide: Text.ElideRight
                        font.weight: Font.Medium
                    }
                    Text {
                        width: parent.width
                        text: audio.ready ? audio.time(audio.position) + " / " + audio.time(audio.player.duration)
                            : audio.fraction ? Math.round(audio.fraction * 100) + "%" : audio.artist
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: dock.ink
                        opacity: 0.8
                        font.pixelSize: 12
                    }
                }
                onClicked: manager.openTrack(audio)
            }
            AudioSpeed {
                controller: manager
                visible: dock.width >= (heart.visible ? 390 : 348)
            }
            DockAction {
                glyph: "previous"
                label: qsTr("Back 10 seconds")
                enabled: audio.ready
                onClicked: audio.seek(-10000)
            }
            DockAction {
                glyph: "next"
                label: qsTr("Forward 30 seconds")
                enabled: audio.ready
                onClicked: audio.seek(30000)
            }
            DockAction {
                id: heart
                visible: !!manager.audioSource
                enabled: manager.canHeart
                glyph: "heart"
                property string pressedId: ""
                onPressed: pressedId = manager.audioId
                onClicked: if (pressedId === manager.audioId) manager.sendHeart()
                label: manager.heartPending ? qsTr("Waiting for approval")
                    : manager.audioSource?.heartSent ? qsTr("Heart sent") : qsTr("React to the audio post with 🧡") + " (Alt+H)"
                icon.source: sent.visible || manager.heartPending ? "" : "qrc:/icons/heart.svg"
                OwnReaction {
                    id: sent
                    anchors.centerIn: parent
                    note: ({ownReaction: !!manager.audioSource?.heartSent && !manager.heartPending, ownEmoji: "🧡"})
                }
                BusyIndicator {
                    anchors.centerIn: parent
                    width: 26
                    height: 26
                    running: manager.heartPending
                    visible: running
                }
            }
            DockAction {
                glyph: "close"
                label: qsTr("Stop audio")
                onClicked: manager.stopAudio()
            }
        }
    }
    Popup {
        id: screen
        parent: Overlay.overlay
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        modal: true
        focus: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: "black" }
        // Qt blocks shortcuts outside a modal popup, including its opener.
        contentItem: Item {
            ScreenKey { sequence: "Ctrl+Shift+M"; autoRepeat: false; onActivated: mini.present() }
            ScreenKey { sequence: "F"; onActivated: manager.close() }
            ScreenKey { sequence: "U"; onActivated: manager.pinned.sound() }
            ScreenKey { sequence: "Ctrl+Space"; onActivated: manager.pinned.toggle() }
            ScreenKey { sequence: "Escape"; onActivated: manager.close() }
            ScreenKey { sequence: "Space"; onActivated: manager.pinned.toggle() }
            ScreenKey { sequence: "Left"; onActivated: manager.pinned.seek(-10000) }
            ScreenKey { sequence: "Right"; onActivated: manager.pinned.seek(10000) }
            ScreenKey { sequence: "Up"; onActivated: manager.pinned.adjust(0.1) }
            ScreenKey { sequence: "Down"; onActivated: manager.pinned.adjust(-0.1) }
            ScreenKey { sequence: "+"; onActivated: manager.pinned.adjust(0.1) }
            ScreenKey { sequence: "-"; onActivated: manager.pinned.adjust(-0.1) }
            ScreenKey { sequence: "H"; autoRepeat: false; onActivated: manager.pinned.toggleControls() }
            ScreenKey { sequence: "A"; autoRepeat: false; onActivated: manager.chooseVideoOption("audio") }
            ScreenKey { sequence: "Shift+C"; autoRepeat: false; onActivated: manager.chooseVideoOption("subtitles") }
            ScreenKey { sequence: "Shift+X"; autoRepeat: false; onActivated: manager.chooseVideoOption("speed") }
            ScreenKey { sequence: "C"; onActivated: manager.pinned.nextSubtitle() }
            ScreenKey { sequence: "X"; onActivated: {
                manager.pinned.nextRate()
                manager.pinned.feedback(manager.pinned.rate + "×")
            } }
            ScreenKey { sequence: "Shift+Up"; onActivated: manager.pinned.dim(10) }
            ScreenKey { sequence: "Shift+Down"; onActivated: manager.pinned.dim(-10) }
            ScreenKey { sequence: "Y"; onActivated: manager.pinned.copy() }
            ScreenKey { sequence: "Alt+O"; autoRepeat: false; onActivated: manager.pinned.openFile() }
            ScreenKey { sequence: "Ctrl+Shift+S"; autoRepeat: false; onActivated: manager.pinned.openFile(true) }
            ScreenKey { sequence: "Ctrl+C"; autoRepeat: false; onActivated: manager.pinned.share() }
            ScreenKey { sequence: "S"; autoRepeat: false; onActivated: manager.pinned.save() }
            ScreenKey { sequence: "Shift+S"; autoRepeat: false; onActivated: manager.pinned.cancelCopy() }
        }
    }
    component MediaKey: Shortcut { enabled: manager.available && !manager.fullscreen && !manager.pickingApp && !manager.choosingSpeed && !!manager.current }
    component ScreenKey: Shortcut { enabled: !manager.compactActive && manager.fullscreen && !manager.pickingApp && !videoChoices.visible }
    Shortcut {
        sequence: "Ctrl+Shift+Space"
        enabled: manager.available && !manager.fullscreen && (!!audio.token || !!manager.current?.audioOnly)
        onActivated: {
            manager.audioRate = manager.nextSpeed(manager.audioRate)
            manager.speedChanged(qsTr("Audio speed %1×").arg(manager.audioRate))
        }
    }
    Shortcut {
        sequence: "Alt+H"
        enabled: manager.canHeart && manager.available
        autoRepeat: false
        onActivated: manager.sendHeart()
    }
    MediaKey { sequence: "Ctrl+Space"; onActivated: manager.current.toggle() }
    MediaKey { sequence: "F"; onActivated: manager.expand(manager.current) }
    MediaKey { sequence: "U"; onActivated: manager.current.sound() }
}
