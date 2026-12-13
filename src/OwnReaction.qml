pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: reaction
    required property var note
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
    Text {
        visible: !custom.visible
        anchors.centerIn: parent
        color: "#ff8a00"
        font.pixelSize: 18
        textFormat: Text.PlainText
        text: reaction.note.ownEmojiImage ? "◌" : reaction.note.ownEmoji === "+" ? "♥" : reaction.note.ownEmoji || ""
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }
}
