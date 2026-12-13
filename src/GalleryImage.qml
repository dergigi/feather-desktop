pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

// Keep the input surface fixed while the photo moves underneath it.
Item {
    id: view
    required property string url
    required property bool available
    property bool localFile: false
    signal toggleControls()
    signal hideControls()
    signal navigate(int direction)
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    property int brightness: 100
    property double attempt: 0
    readonly property bool loaded: photo.status === Image.Ready && photo.implicitWidth > 1
    readonly property bool failed: photo.status === Image.Error || (photo.status === Image.Ready && !loaded)
    readonly property real ratio: loaded ? photo.implicitWidth / Math.max(1, photo.implicitHeight) : 1
    readonly property real fitWidth: Math.min(width, height * ratio)
    readonly property real fitHeight: fitWidth / ratio
    Accessible.role: Accessible.Graphic
    Accessible.description: qsTr("Space for controls, plus and minus to zoom")
    Accessible.onPressAction: if (available) toggleControls()
    Accessible.onIncreaseAction: if (available) magnify(Math.max(2.5, zoom * 1.4))
    Accessible.onDecreaseAction: if (available) reset()
    clip: true
    onUrlChanged: { attempt = 0; reset() }
    onWidthChanged: pan(panX, panY)
    onHeightChanged: pan(panX, panY)
    function reset() { zoom = 1; panX = 0; panY = 0 }
    function pan(x, y) {
        const mx = Math.max(0, (fitWidth * zoom - width) / 2)
        const my = Math.max(0, (fitHeight * zoom - height) / 2)
        panX = Math.max(-mx, Math.min(mx, x))
        panY = Math.max(-my, Math.min(my, y))
    }
    function move(dx, dy) { pan(panX - width * dx / 5, panY - height * dy / 5) }
    function magnify(next, x = width / 2, y = height / 2) {
        if (!loaded) return
        if (next < 1.02) { reset(); return }
        const factor = Math.min(5, next) / zoom
        zoom = Math.min(5, next)
        // The point under the cursor stays put until an edge meets the viewport.
        pan(panX * factor + (x - width / 2) * (1 - factor),
            panY * factor + (y - height / 2) * (1 - factor))
        hideControls()
    }
    function dim(level) {
        brightness = Math.max(1, Math.min(100, Math.round(level)))
        feedback.restart()
    }
    function retry() { if (failed) attempt = Date.now() }
    Item {
        x: (view.width - width) / 2 + view.panX
        y: (view.height - height) / 2 + view.panY
        width: view.fitWidth * view.zoom
        height: view.fitHeight * view.zoom
        Image {
            id: photo
            anchors.fill: parent
            cache: !view.localFile
            autoTransform: true
            source: view.localFile ? (view.url.startsWith("file:///") ? view.url + "#retry" + view.attempt : "")
                : view.url ? backend.imageSource(view.url) + (view.attempt ? "/retry/" + view.attempt : "") : ""
            asynchronous: true
            sourceSize: Qt.size(4096, 4096)
            fillMode: Image.PreserveAspectFit
            visible: !animation.ready
        }
        GifOverlay { id: animation; poster: photo; playing: view.available }
    }
    Rectangle { anchors.fill: parent; color: "black"; opacity: 1 - view.brightness / 100 }
    TapHandler {
        enabled: view.available
        exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
        onSingleTapped: view.toggleControls()
        onDoubleTapped: point => view.magnify(view.zoom > 1 ? 1 : 2.5, point.position.x, point.position.y)
    }
    WheelHandler {
        enabled: view.available
        target: null
        onWheel: event => {
            if (event.angleDelta.y)
                view.magnify(view.zoom * Math.pow(1.15, event.angleDelta.y / 120), event.x, event.y)
        }
    }
    PinchHandler {
        id: pinch
        target: null
        enabled: view.available && view.loaded
        property real start: 1
        property point previous
        onActiveChanged: if (active) {
            start = view.zoom
            previous = centroid.position
        }
        onActiveScaleChanged: if (active) {
            view.magnify(start * activeScale, previous.x, previous.y)
            view.pan(view.panX + centroid.position.x - previous.x, view.panY + centroid.position.y - previous.y)
            previous = centroid.position
        }
    }
    DragHandler {
        target: null
        enabled: view.available && !pinch.active
        maximumPointCount: 1
        property string mode: ""
        property real originX
        property real originY
        property int light
        onActiveChanged: if (active) {
            originX = view.panX
            originY = view.panY
            light = view.brightness
            mode = view.zoom > 1 ? "pan" : ""
            updateDrag()
        }
        onActiveTranslationChanged: if (active) updateDrag()
        function updateDrag() {
            const dx = centroid.position.x - centroid.pressPosition.x
            const dy = centroid.position.y - centroid.pressPosition.y
            if (!mode) mode = Math.abs(dx) > Math.abs(dy) ? "page" : "light"
            if (mode === "pan") view.pan(originX + dx, originY + dy)
            else if (mode === "light") view.dim(light - 100 * dy / Math.max(1, view.height))
        }
        onGrabChanged: (transition, point) => {
            if (transition !== PointerDevice.UngrabExclusive || point.state !== EventPoint.Released || mode !== "page") return
            const travel = point.position.x - point.pressPosition.x
            if (Math.abs(travel) > Math.min(96, view.width / 6)) view.navigate(travel > 0 ? -1 : 1)
        }
    }
    BusyIndicator {
        anchors.centerIn: parent
        width: 32; height: 32
        running: photo.status === Image.Loading
    }
    ToolButton {
        anchors.centerIn: parent
        visible: view.failed
        icon.source: "qrc:/icons/sync.svg"
        text: qsTr("Retry image")
        display: AbstractButton.IconOnly
        implicitWidth: 48
        implicitHeight: 48
        Accessible.name: text
        onClicked: view.retry()
        background: Rectangle { radius: 24; color: theme.light ? "#f0f9ff" : "#172d3a" }
    }
    Timer { id: feedback; interval: 800 }
    Rectangle {
        anchors.centerIn: parent
        visible: feedback.running
        radius: 24
        color: "#b3000000"
        width: row.width + 32
        height: row.height + 32
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            ControlsImpl.IconImage { width: 24; height: 24; source: "qrc:/icons/brightness.svg"; color: "white" }
            Label { anchors.verticalCenter: parent.verticalCenter; color: "white"; text: view.brightness + "%" }
        }
    }
}
