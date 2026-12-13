pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Popup {
    id: picker
    required property var ownerClip
    required property var speeds
    property string category: ""
    property var decoder: null
    readonly property bool captions: category === "subtitles"
    readonly property bool sound: category === "audio"
    readonly property string title: captions ? qsTr("Subtitles") : sound ? qsTr("Audio track") : qsTr("Playback speed")
    readonly property var labels: !decoder ? [] : captions ? [qsTr("Subtitles off"), ...decoder.subtitleTracks]
        : sound ? decoder.audioTracks : speeds.map(value => value + "×")
    readonly property int selected: !decoder || !ownerClip ? -1 : captions ? decoder.subtitleTrack + 1
        : sound ? decoder.audioTrack : speeds.indexOf(ownerClip.rate)

    function show(kind) {
        if (!ownerClip?.ready || visible) return
        if (kind === "audio" && !ownerClip.player.audioTracks.length) { ownerClip.feedback(qsTr("No audio track")); return }
        if (kind === "subtitles" && !ownerClip.player.subtitleTracks.length) { ownerClip.feedback(qsTr("No subtitles")); return }
        category = kind
        decoder = ownerClip.player
        open()
    }
    function choose(index) {
        if (!ownerClip || !decoder || ownerClip.player !== decoder || index < 0 || index >= labels.length) return
        if (captions) ownerClip.setSubtitle(index - 1)
        else if (sound) {
            decoder.audioTrack = index
            ownerClip.feedback(qsTr("Audio · %1").arg(labels[index]))
        } else {
            ownerClip.videoRate = speeds[index]
            ownerClip.feedback(labels[index])
        }
        close()
    }
    readonly property bool attached: !!ownerClip && !!decoder && ownerClip.player === decoder
    onAttachedChanged: if (!attached) close()
    onOpened: {
        choices.currentIndex = Math.max(0, selected)
        choices.positionViewAtIndex(choices.currentIndex, ListView.Contain)
        choices.forceActiveFocus()
    }
    onClosed: {
        decoder = null
        ownerClip?.reveal()
    }
    // Route the next keystroke to the list immediately, including when
    // opening and selecting a track in quick succession.
    enter: Transition {}
    exit: Transition {}
    modal: true
    focus: true
    anchors.centerIn: parent
    width: Math.min(350, parent.width - 32)
    height: Math.min(parent.height - 32, 80 + 44 * labels.length)
    padding: 14
    background: Rectangle { radius: 22; color: "#18232b" }
    Overlay.modal: Rectangle { color: "#66000000" }
    contentItem: Column {
        Label {
            leftPadding: 12
            height: 44
            text: picker.title
            color: "#e5edf2"
            font.pixelSize: 17
            font.weight: Font.DemiBold
            verticalAlignment: Text.AlignVCenter
        }
        ListView {
            id: choices
            focus: true
            width: parent.width
            height: parent.height - 44
            clip: true
            model: picker.labels
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationWraps: true
            Keys.onReturnPressed: picker.choose(currentIndex)
            Keys.onEnterPressed: picker.choose(currentIndex)
            Keys.onSpacePressed: picker.choose(currentIndex)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_J) incrementCurrentIndex()
                else if (event.key === Qt.Key_K) decrementCurrentIndex()
                else return
                event.accepted = true
            }
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: choice
                required property int index
                required property string modelData
                width: choices.width
                height: 44
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData
                Accessible.checkable: true
                Accessible.checked: index === picker.selected
                background: Rectangle {
                    radius: 12
                    color: choice.ListView.isCurrentItem ? "#203846" : choice.hovered ? "#20303b" : "transparent"
                }
                contentItem: Label {
                    text: choice.modelData
                    textFormat: Text.PlainText
                    color: "#e5edf2"
                    rightPadding: 34
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
                ControlsImpl.IconImage {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    visible: choice.Accessible.checked
                    source: "qrc:/icons/check.svg"
                    sourceSize: Qt.size(20, 20)
                    color: "#79c4f2"
                }
                onClicked: picker.choose(index)
            }
        }
    }
}
