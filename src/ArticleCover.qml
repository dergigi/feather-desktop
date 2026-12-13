pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Effects

Item {
    id: cover
    required property var note
    required property real unit
    required property bool reader
    signal open()

    readonly property int inset: reader ? 24 : 16
    readonly property real minimum: reader ? Math.max(280, Math.min(440, width * 0.9))
                                           : Math.max(180, Math.min(320, width * 0.625))
    implicitHeight: Math.max(minimum, headline.implicitHeight + 64 + 2 * inset)

    Rectangle {
        id: surface
        anchors.fill: parent
        color: theme.light ? "#e1f2fc" : "#203846"
        radius: cover.reader ? 0 : 12
        clip: true
        Image {
            id: picture
            anchors.fill: parent
            source: cover.visible && cover.note.photo ? backend.imageSource(cover.note.photo) : ""
            asynchronous: true
            sourceSize: Qt.size(1440, 960)
            fillMode: Image.PreserveAspectCrop
        }
        BusyIndicator {
            anchors.centerIn: parent
            width: 28
            height: width
            running: picture.status === Image.Loading
        }
        Rectangle {
            anchors.fill: parent
            visible: !!headline.text
            gradient: Gradient {
                GradientStop { position: 0; color: "#00000000" }
                GradientStop { position: 0.35; color: "#00000000" }
                GradientStop { position: 1; color: "#e6000000" }
            }
        }
        Text {
            id: headline
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: cover.inset
            text: (cover.note.title || "").trim()
            textFormat: Text.PlainText
            font.pixelSize: cover.unit * (cover.reader ? 2 : 1.375)
            font.weight: Font.Medium
            lineHeight: 1.2
            color: "white"
            wrapMode: Text.Wrap
            maximumLineCount: cover.reader ? 2147483647 : 3
            elide: Text.ElideRight
        }

        // Only the compact recipe card needs rounded corners.
        layer.enabled: visible && !cover.reader && GraphicsInfo.api !== GraphicsInfo.Software
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: corners
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }
    Rectangle {
        id: corners
        anchors.fill: parent
        visible: false
        radius: surface.radius
        layer.enabled: surface.layer.enabled
    }
    ToolButton {
        id: action
        anchors.fill: parent
        visible: cover.reader
        Accessible.name: qsTr("Open article cover")
        Accessible.description: headline.text
        background: Rectangle {
            color: "transparent"
            border.width: action.visualFocus ? 2 : 0
            border.color: theme.light ? "#2479a9" : "#79c4f2"
        }
        onClicked: cover.open()
    }
}
