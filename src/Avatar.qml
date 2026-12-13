import QtQuick
import QtQuick.Effects

Rectangle {
    id: avatar
    required property var person
    width: 38
    height: width
    radius: width/2
    color: theme.light ? "#f0f9ff" : "#172d3a"
    Text {
        anchors.centerIn: parent
        font.pixelSize: avatar.width * 0.42
        color: theme.light ? "#2479a9" : "#79c4f2"
        textFormat: Text.PlainText
        text: (avatar.person.name || "").slice(0,1).toUpperCase()
    }
    Image {
        anchors.fill: parent
        source: backend.imageSource(avatar.person.avatar || "")
        asynchronous: true
        sourceSize: Qt.size(96,96)
        fillMode: Image.PreserveAspectCrop
        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && status === Image.Ready
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }
    Rectangle { id: mask; anchors.fill: parent; radius: width/2; layer.enabled: true; visible: false }
}
