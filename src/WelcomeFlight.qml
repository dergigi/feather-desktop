// Adapted from Feather's Onboarding.kt and splash_feather.xml (MIT, Gigi).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Rectangle {
    id: welcome
    required property bool signedIn
    required property bool available
    required property bool animate
    required property color ink
    required property color panel
    required property color tint
    required property color rail
    required property var discovered
    signal login()
    signal reveal(string page)
    signal dismissed(bool showSearch)
    property string selected: "home"
    property real fall: 0
    property bool leaving: false
    readonly property bool ready: visible && available
    readonly property bool exploring: ready && signedIn && !leaving

    function finish(skip) {
        if (!leaving && signedIn && !skip && selected !== "home" && selected !== "search")
            reveal(selected)
        if (skip || leaving || !animate) {
            flight.stop()
            const showSearch = !skip && signedIn && selected === "search"
            dismissed(showSearch)
            return
        }
        leaving = true
        flight.start()
    }
    function advance() {
        if (!signedIn) login()
        else finish(false)
    }
    Shortcut { sequences: ["Return", "Enter", "Space"]; enabled: welcome.ready; onActivated: welcome.advance() }
    Shortcut { sequences: ["A", "N", "Ctrl+N"]; autoRepeat: false; enabled: welcome.ready && !welcome.signedIn; onActivated: welcome.login() }
    Shortcut { sequence: "Escape"; enabled: welcome.ready; onActivated: welcome.finish(true) }
    Shortcut { sequences: ["Right", "]"]; enabled: welcome.exploring; onActivated: preview.move(1) }
    Shortcut { sequences: ["Left", "["]; enabled: welcome.exploring; onActivated: preview.move(-1) }
    Shortcut { sequence: "Ctrl+Tab"; enabled: welcome.exploring; onActivated: preview.cycle(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: welcome.exploring; onActivated: preview.cycle(-1) }
    Shortcut { sequence: "Home"; enabled: welcome.exploring; onActivated: welcome.selected = "home" }

    SequentialAnimation {
        id: flight
        PauseAnimation { duration: 180 }
        NumberAnimation { target: welcome; property: "fall"; to: 1; duration: 2400 }
        NumberAnimation { target: welcome; property: "opacity"; to: 0; duration: 800; easing.type: Easing.InOutCubic }
        ScriptAction { script: welcome.finish(false) }
    }
    // A drag changes the preview. Only a separate click accepts it.
    MouseArea {
        anchors.fill: parent
        onClicked: if (welcome.ready && !swipe.active) welcome.advance()
        DragHandler {
            id: swipe
            target: null
            enabled: welcome.exploring
            yAxis.enabled: false
            onGrabChanged: (transition, point) => {
                if (transition === PointerDevice.UngrabExclusive && point.state === EventPoint.Released
                        && Math.abs(activeTranslation.x) > 36) preview.move(activeTranslation.x < 0 ? 1 : -1)
            }
        }
        Timer { id: cooldown; interval: 260 }
        WheelHandler {
            enabled: welcome.exploring
            orientation: Qt.Horizontal
            target: null
            onWheel: event => {
                if (!cooldown.running && event.angleDelta.x) {
                    preview.move(event.angleDelta.x < 0 ? 1 : -1)
                    cooldown.start()
                }
            }
        }
    }
    Image {
        id: plume
        readonly property real sway: Math.sin(welcome.fall * Math.PI * 3)
        readonly property var colors: ["#7AC8EE", "#B39DDB", "#81C784", "#FFB74D", "#F48FB1"]
        readonly property string body: welcome.selected === "home" ? "#79C4F2" : colors[(preview.index + 3) % 5]
        // Keep the white stem when recoloring the body for adjacent feeds.
        source: "data:image/svg+xml," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" fill="none"><path fill="' + body + '" d="M78 9C57 9 34 24 29 49C26 58 29 67 33 73L23 90C21 95 26 97 29 92L40 74C58 73 72 57 76 40L63 46L78 31C81 20 83 9 78 9Z M33 66C29 60 23 52 24 43C17 56 21 71 29 76Z"/><path stroke="#fff" stroke-width="2.7" stroke-linecap="round" d="M34 75Q48 47 65 27"/></svg>')
        sourceSize: Qt.size(576, 576)
        width: Math.min(288, welcome.height - 290, welcome.width - 60)
        height: width
        x: (welcome.width - width) / 2 + sway * welcome.width * 0.1 + (swipe.active ? swipe.activeTranslation.x : 0)
        y: (welcome.height - height) / 2 + welcome.fall * (welcome.height / 2 + height * 1.5)
        rotation: sway * 18
    }
    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 16, 704)
        height: parent.height
        ToolButton {
            id: connectButton
            anchors.right: parent.right
            anchors.rightMargin: 18
            y: 14
            width: 48
            height: 48
            icon.source: welcome.signedIn ? "qrc:/icons/check.svg" : "qrc:/icons/login.svg"
            icon.color: welcome.tint
            Accessible.name: welcome.signedIn ? qsTr("Signed in") : qsTr("Connect your signer")
            scale: 0.85 + 0.15 * opacity
            opacity: 0
            Component.onCompleted: opacity = 1
            Behavior on opacity { NumberAnimation { duration: welcome.animate ? 450 : 0; easing.type: Easing.InOutCubic } }
            background: Rectangle {
                anchors.centerIn: parent
                width: 40; height: 40; radius: 20
                border.width: 2
                color: welcome.panel
                border.color: connectButton.hovered || connectButton.visualFocus ? welcome.tint : welcome.rail
            }
            onClicked: welcome.advance()
        }
        FirstUseHint {
            anchors.right: parent.right
            anchors.rightMargin: 18
            y: 68
            pointsUp: true
            opacity: !welcome.signedIn && connectButton.opacity === 1 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: welcome.animate ? 180 : 0 } }
            surface: welcome.panel
            ink: welcome.ink
            text: qsTr("Press Enter to connect your signer.")
            onClicked: welcome.advance()
        }
    }
    FirstUseHint {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 64
        visible: welcome.signedIn && !welcome.leaving
        surface: welcome.panel
        ink: welcome.ink
        text: qsTr("Use [ and ] to switch feeds.") + "\n" + qsTr("Press Enter to open %1.").arg(preview.feeds[preview.index]?.[2] || qsTr("Posts"))
        onClicked: welcome.advance()
    }
    FeedSelector {
        id: preview
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        visible: welcome.signedIn
        enabled: welcome.exploring
        page: welcome.selected
        profile: false
        mainFeed: true
        animate: welcome.animate
        discovered: welcome.discovered
        color: welcome.panel
        tint: welcome.tint
        secondary: welcome.ink
        onNavigate: page => welcome.selected = page
        onReturnToPosts: welcome.selected = "home"
    }
}
