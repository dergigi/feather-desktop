pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Row {
    id: placeholder
    required property var entry
    required property color accent
    required property real unit
    spacing: 12
    // A relay refresh can replace the entry object without
    // changing its target. Only a new article starts the clock.
    readonly property string articleKey: placeholder.entry.articleHint ? placeholder.entry.key : ""
    onArticleKeyChanged: {
        if (articleKey) deadline.restart()
        else deadline.stop()
    }
    Timer { id: deadline; interval: 12000 }
    Item {
        width: 20; height: 20
        anchors.verticalCenter: parent.verticalCenter
        BusyIndicator {
            anchors.fill: parent
            running: deadline.running
            visible: running
            Accessible.name: qsTr("Loading original…")
        }
        ControlsImpl.IconImage {
            anchors.fill: parent
            visible: !deadline.running
            source: placeholder.entry.browser ? "qrc:/icons/external.svg"
                : placeholder.articleKey ? "qrc:/icons/article.svg" : "qrc:/icons/chat.svg"
            color: placeholder.accent
        }
    }
    Text {
        width: Math.max(0, parent.width - 32)
        anchors.verticalCenter: parent.verticalCenter
        text: (placeholder.entry.name || "") + (placeholder.entry.browser ? " · " + qsTr("Open in browser") : "")
        textFormat: Text.PlainText
        elide: Text.ElideMiddle
        color: placeholder.accent
        font.pixelSize: placeholder.unit
    }
}
