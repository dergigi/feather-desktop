pragma ComponentBehavior: Bound
import QtQuick

// A delegate can be alive in the list's cache long after its last pixel
// left the screen. Subscribe only while the caller can see the claim.
Item {
    id: watch
    required property string claim
    required property string author
    required property bool exposed
    visible: false
    property int token: 0
    property var info: ({})
    property bool ready: false
    readonly property string key: JSON.stringify([author, claim])
    readonly property bool active: ready && exposed && backend.loggedIn && !!claim && !!author
        && (Window.active || accountBridge.preview)

    function stop() {
        delay.stop()
        if (token) identities.release(token)
        token = 0
    }
    function refresh() {
        stop()
        if (active) { delay.interval = 100; delay.start() }
    }
    function apply(value) {
        info = value
        token = value.token || 0
        if (active && value.expiresInMs > 0) {
            delay.interval = value.expiresInMs
            delay.restart()
        }
    }
    onKeyChanged: {
        info = claim && author ? identities.local(claim, author) : ({})
        refresh()
    }
    onActiveChanged: refresh()
    Component.onCompleted: ready = true
    Component.onDestruction: stop()
    Timer {
        id: delay
        interval: 100
        onTriggered: {
            if (!watch.active) return
            watch.stop()
            watch.apply(identities.watch(watch.claim, watch.author))
        }
    }
    Connections {
        target: identities
        function onResult(token, info) {
            if (watch.active && watch.token === token) watch.apply(info)
        }
    }
}
