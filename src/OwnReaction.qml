pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: reaction
    required property var note
    property Account session: null
    property string targetId: ""
    onTargetIdChanged: { pop.stop(); scale = 1 }
    Connections {
        target: reaction.session
        function onReactionAdded(id) {
            if (id === reaction.targetId && Application.styleHints.accessibility?.motionPreference !== Qt.ReducedMotion) pop.restart()
        }
    }
    SequentialAnimation on scale {
        id: pop
        running: false
        NumberAnimation { from: 1; to: 1.2; duration: 90; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
        NumberAnimation { to: 0.96; duration: 100; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
        NumberAnimation { to: 1; duration: 70; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
    }
    width: 36
    height: 24
    visible: !!note.ownReaction
    Image {
        id: custom
        anchors.centerIn: parent
        width: 22
        height: 22
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        sourceSize: Qt.size(66, 66)
        source: reaction.visible && reaction.note.ownEmojiImage ? backend.imageSource(reaction.note.ownEmojiImage) : ""
        visible: status === Image.Ready && implicitWidth > 1
    }
    ControlsImpl.IconImage {
        id: like
        anchors.centerIn: parent
        visible: !reaction.note.ownEmoji || reaction.note.ownEmoji === "+"
        source: "qrc:/icons/heart-filled.svg"
        sourceSize: Qt.size(20, 20)
        color: "#ff8a00"
    }
    Text {
        visible: !custom.visible && !like.visible
        anchors.centerIn: parent
        color: "#ff8a00"
        font.pixelSize: 18
        textFormat: Text.PlainText
        text: reaction.note.ownEmojiImage ? "◌" : reaction.note.ownEmoji === "-" ? "−" : reaction.note.ownEmoji || ""
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }
}
