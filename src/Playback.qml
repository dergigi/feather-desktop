import QtQuick
import QtQuick.Controls

Item {
    id: manager
    required property Item viewport
    required property bool suspended
    required property string identity
    property var clips: []
    property var pinned: null
    property var audible: null
    property var histories: []
    readonly property bool fullscreen: !!pinned
    readonly property Item stage: screen.contentItem
    readonly property bool available: !!identity && !suspended && manager.Window.active
    readonly property var current: pinned || clips.find(c => c && c.selected && c.visible && distance(c) >= 0)
    property int oldVisibility: Window.Windowed

    function remember(clip) {
        if (!clip.token || !identity || !clip.watched) return
        const url = clip.sourceUrl
        const state = { url: url, position: clip.position, paused: clip.paused,
                        rate: clip.rate, volume: clip.level, audible: audible === clip }
        histories = histories.filter(h => h.url !== url).slice(-63).concat([state])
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
        const top = clip.mapToItem(viewport, 0, 0).y
        return (top >= viewport.height || top + clip.height <= 0) ? -1
            : Math.abs(top + (clip.height - viewport.height) / 2)
    }
    function listen(clip) {
        if (audible && audible.audioOnly && audible !== clip) audible.pause()
        audible = clip
    }
    function start(clip) {
        if (!available || !clip.sourceUrl) return
        const others = clips.filter(c => c && c.token && c !== clip)
        if (others.length >= 3) {
            others.sort((a, b) => distance(b) - distance(a))
            const last = others.find(c => c !== audible) || others[0]
            last.stop()
        }
        clip.begin(histories.find(h => h.url === clip.sourceUrl))
    }
    function plan() {
        settle.stop()
        for (const clip of clips) {
            if (clip && clip.token && (!available || (pinned ? clip !== pinned : distance(clip) < 0)))
                clip.stop()
        }
        if (available) settle.restart()
    }
    function activate() {
        if (!available) return
        if (pinned) { start(pinned); return }
        const visible = clips.filter(c => c && c.sourceUrl && distance(c) >= 0)
        visible.sort((a, b) => distance(a) - distance(b))
        let count = visible.filter(c => c.token).length
        for (const clip of visible) {
            if (count === 3) break
            if (clip.token || clip.audioOnly) continue
            start(clip)
            ++count
        }
    }
    function expand(clip) {
        if (clip.audioOnly || !available) return
        if (pinned) { close(); return }
        pinned = clip
        oldVisibility = manager.Window.window.visibility
        screen.open()
        manager.Window.window.showFullScreen()
        start(clip)
        clip.reveal()
    }
    function close() {
        if (!pinned) return
        screen.close()
        manager.Window.window.visibility = oldVisibility
        pinned = null
    }
    onPinnedChanged: plan()
    onAvailableChanged: plan()
    onIdentityChanged: {
        for (const clip of clips) if (clip) clip.stop()
        histories = []
        if (pinned) close()
        plan()
    }
    Timer { id: settle; interval: 130; onTriggered: manager.activate() }
    Connections {
        target: manager.viewport
        function onContentYChanged() { manager.plan() }
        function onHeightChanged() { manager.plan() }
        function onWidthChanged() { manager.plan() }
        function onVisibleChanged() { manager.plan() }
        function onContentHeightChanged() { manager.plan() }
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
        contentItem: Item {}
    }
    component MediaKey: Shortcut { enabled: manager.available && !!manager.current }
    component ScreenKey: Shortcut { enabled: manager.fullscreen }
    MediaKey { sequence: "Ctrl+Space"; onActivated: manager.current.toggle() }
    MediaKey { sequence: "F"; onActivated: manager.expand(manager.current) }
    MediaKey { sequence: "U"; onActivated: manager.current.sound() }
    ScreenKey { sequence: "Escape"; onActivated: manager.close() }
    ScreenKey { sequence: "Space"; onActivated: manager.pinned.toggle() }
    ScreenKey { sequence: "Left"; onActivated: manager.pinned.seek(-10000) }
    ScreenKey { sequence: "Right"; onActivated: manager.pinned.seek(10000) }
    ScreenKey { sequence: "Up"; onActivated: manager.pinned.adjust(0.1) }
    ScreenKey { sequence: "Down"; onActivated: manager.pinned.adjust(-0.1) }
    ScreenKey { sequence: "+"; onActivated: manager.pinned.adjust(0.1) }
    ScreenKey { sequence: "-"; onActivated: manager.pinned.adjust(-0.1) }
    ScreenKey { sequence: "Y"; onActivated: manager.pinned.copy() }
    ScreenKey { sequence: "S"; onActivated: manager.pinned.save() }
}
