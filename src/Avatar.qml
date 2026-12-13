import QtQuick

Rectangle {
    id: avatar
    required property var person
    width: 36
    height: width
    radius: width/2
    color: theme.light ? "#f0f9ff" : "#172d3a"
    Text {
        anchors.centerIn: parent
        font.weight: Font.Medium
        font.pixelSize: avatar.width * 0.42
        color: theme.light ? "#2479a9" : "#79c4f2"
        textFormat: Text.PlainText
        text: (avatar.person.name || "").slice(0,1).toUpperCase()
    }
    AvatarPicture { url: avatar.person.avatar || "" }
}
