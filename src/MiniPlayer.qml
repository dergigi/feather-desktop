pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Window {
    id: mini
    required property var controller
    readonly property var track: controller.sessionClip
    readonly property bool audio: !!track?.audioOnly
    readonly property bool seekable: !!track?.player?.seekable && duration > 0
    readonly property int duration: track?.player?.duration || track?.durationMs || 0
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color accent: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color wash: theme.light ? "#e1f2fc" : "#203846"
    title: qsTr("Feather player")
    flags: Qt.Dialog | Qt.FramelessWindowHint
    color: theme.light ? "#ffffff" : "#10171c"
    width: 410; height: 190
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: accent

    function present() {
        if (!track) return
        showNormal()
        requestActivate()
    }
    function visit() {
        if (!track || !track.noteId || controller.suspended || controller.pickingApp) return
        hide()
        controller.raiseSource()
    }
    onTrackChanged: if (!track) hide()
    Connections {
        target: mini.controller.Window.window
        function onClosing() { mini.hide() }
    }
    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            if (!mini.active || !mini.track) return
            const key = event.key
            const mods = event.modifiers & ~Qt.KeypadModifier
            if (event.isAutoRepeat && key !== Qt.Key_Left && key !== Qt.Key_Right) return
            if (mods === (Qt.ControlModifier | Qt.ShiftModifier) && key === Qt.Key_M) mini.hide()
            else if (mods === Qt.AltModifier && key === Qt.Key_H && mini.audio) mini.controller.sendHeart()
            else if (mods) return
            else if (key === Qt.Key_Escape) mini.hide()
            else if (key === Qt.Key_Space) mini.track.toggle()
            else if (key === Qt.Key_Left || key === Qt.Key_Right) mini.controller.skip(key === Qt.Key_Right)
            else if (key === Qt.Key_X) mini.controller.cycleRate()
            else if (key === Qt.Key_U) mini.track.sound()
            else if (key === Qt.Key_Return || key === Qt.Key_Enter) mini.visit()
            else return
            event.accepted = true
        }
    }

    component ControlButton: ToolButton {
        id: action
        required property string hint
        property string glyph: ""
        Layout.preferredHeight: 44
        Layout.preferredWidth: 44
        focusPolicy: Qt.NoFocus
        icon.source: glyph ? "qrc:/icons/" + glyph + ".svg" : ""
        icon.width: 23; icon.height: 23
        icon.color: mini.ink
        Material.foreground: mini.ink
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 450
        background: Rectangle {
            radius: height / 2
            color: action.hovered ? mini.wash : "transparent"
        }
    }
    MouseArea {
        anchors.fill: parent
        onPressed: mini.startSystemMove()
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 4
        RowLayout {
            spacing: 14
            Image {
                Layout.preferredWidth: 60
                Layout.preferredHeight: 60
                source: mini.visible && mini.controller.session?.coverUrl || "qrc:/feather-desktop.svg"
                fillMode: Image.PreserveAspectCrop
                sourceSize: Qt.size(120, 120)
                asynchronous: true
            }
            ItemDelegate {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 60
                focusPolicy: Qt.NoFocus
                padding: 0
                enabled: !!mini.track?.noteId && !mini.controller.suspended && !mini.controller.pickingApp
                Accessible.name: qsTr("Open post")
                onClicked: mini.visit()
                contentItem: Column {
                    topPadding: 8
                    spacing: 4
                    Text {
                        width: parent.width
                        text: mini.controller.caption(mini.track?.title, mini.audio ? qsTr("Audio") : qsTr("Video"))
                        textFormat: Text.PlainText
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        color: mini.ink
                    }
                    Text {
                        width: parent.width
                        text: mini.controller.caption(mini.track?.artist, "Feather")
                        textFormat: Text.PlainText
                        color: mini.muted
                        elide: Text.ElideRight
                    }
                }
            }
            ControlButton {
                glyph: "close"
                hint: qsTr("Close") + "  Esc"
                onClicked: mini.hide()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            Label {
                text: mini.track?.time(timeline.pressed ? timeline.position * timeline.to : mini.track.position) || "0:00"
                color: mini.muted
                font.pixelSize: 12
            }
            Slider {
                id: timeline
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                enabled: mini.seekable
                live: false
                focusPolicy: Qt.NoFocus
                to: mini.duration || 1
                value: Math.min(to, mini.track?.position || 0)
                property int pressedToken: 0
                onPressedChanged: {
                    if (pressed) pressedToken = mini.track?.token || 0
                    else if (enabled && pressedToken && pressedToken === mini.track?.token) mini.track.seekTo(value)
                }
                Accessible.name: qsTr("Seek")
            }
            Label {
                text: mini.track?.live ? qsTr("Live") : mini.track?.time(mini.duration) || "0:00"
                font.pixelSize: 12
                color: mini.muted
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ControlButton {
                Layout.preferredWidth: 58
                text: Number((mini.track?.rate || 1).toFixed(2)) + "×"
                font.capitalization: Font.MixedCase
                hint: qsTr("Playback speed") + "  X"
                onClicked: mini.controller.cycleRate()
            }
            Item { Layout.fillWidth: true }
            ControlButton {
                glyph: "rewind10"
                icon.width: 28; icon.height: 28
                enabled: mini.seekable
                hint: qsTr("Back 10 seconds") + "  ←"
                onClicked: mini.controller.skip(false)
            }
            ControlButton {
                id: play
                Layout.preferredHeight: 52
                Layout.preferredWidth: 52
                glyph: mini.track?.paused ? "play" : "pause"
                icon.color: theme.light ? "white" : "#082f46"
                hint: mini.track?.paused ? qsTr("Play") : qsTr("Pause")
                background: Rectangle { radius: height / 2; color: mini.accent; opacity: play.hovered ? 0.8 : 1 }
                onClicked: mini.track?.toggle()
            }
            ControlButton {
                glyph: mini.audio ? "ahead30" : "ahead10"
                icon.width: 28; icon.height: 28
                enabled: mini.seekable
                hint: (mini.audio ? qsTr("Forward 30 seconds") : qsTr("Forward 10 seconds")) + "  →"
                onClicked: mini.controller.skip(true)
            }
            Item { Layout.fillWidth: true }
            ControlButton {
                visible: !heart.visible
                Layout.preferredWidth: 58
                glyph: mini.track?.audible ? "volume" : "mute"
                hint: mini.track?.audible ? qsTr("Mute") : qsTr("Unmute")
                onClicked: mini.track?.sound()
            }
            ControlButton {
                id: heart
                Layout.preferredWidth: 58
                visible: mini.audio && !!mini.controller.audioSource
                enabled: mini.controller.canHeart
                property string pressedId: ""
                onPressed: pressedId = mini.controller.audioId
                onClicked: if (pressedId === mini.controller.audioId) mini.controller.sendHeart()
                readonly property bool sent: !!mini.controller.audioSource?.heartSent
                glyph: sent || mini.controller.heartPending ? "" : "heart"
                text: sent ? "🧡" : ""
                hint: mini.controller.heartPending ? qsTr("Waiting for approval") : sent ? qsTr("Heart sent")
                    : qsTr("React to the audio post with 🧡") + "  Alt+H"
                BusyIndicator {
                    anchors.centerIn: parent
                    width: 24; height: 24
                    running: mini.controller.heartPending
                    visible: running
                }
            }
        }
    }
}
