pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: context
    required property string authorName
    required property string excerpt
    property string fallback: ""
    readonly property string summary: authorName ? authorName + (excerpt ? " · " + excerpt : "") : fallback
    required property string glyph
    required property color accent
    required property color muted
    property real textSize: 14
    property bool loading: false
    property bool navigable: false
    property string url: ""
    signal activated()

    implicitHeight: Math.max(48, label.implicitHeight)
    Accessible.role: navigable ? Accessible.Link : Accessible.StaticText
    // Keep the author's name separate from the excerpt for translation.
    Accessible.name: {
        if (loading) return qsTr("Loading earlier conversation") + " · " + summary
        if (!authorName) return summary
        const suffix = excerpt ? " · " + excerpt : ""
        switch (glyph) {
        case "voice": return qsTr("Reply to voice note by %1").arg(authorName) + suffix
        case "play": return qsTr("Reply to video by %1").arg(authorName) + suffix
        case "photo": return qsTr("Reply to image by %1").arg(authorName) + suffix
        case "article": return qsTr("Reply to article by %1").arg(authorName) + suffix
        case "highlight": return qsTr("Reply to highlight by %1").arg(authorName) + suffix
        default: return qsTr("Reply to %1").arg(authorName) + suffix
        }
    }
    Accessible.onPressAction: if (navigable) activated()
    MouseArea {
        anchors.fill: parent
        enabled: context.navigable
        cursorShape: Qt.PointingHandCursor
        hoverEnabled: enabled
        ToolTip.visible: containsMouse && !!context.url
        ToolTip.text: context.url
        onClicked: context.activated()
    }
    ControlsImpl.IconImage {
        visible: !context.loading
        source: "qrc:/icons/" + (context.glyph || "reply") + ".svg"
        sourceSize: Qt.size(18, 18)
        anchors.verticalCenter: parent.verticalCenter
        color: context.accent
    }
    BusyIndicator {
        anchors.verticalCenter: parent.verticalCenter
        width: 18; height: 18
        running: context.loading && context.visible
        visible: running
        Accessible.ignored: true
    }
    Text {
        id: label
        Accessible.ignored: true
        x: 28
        width: Math.max(0, parent.width - x)
        anchors.verticalCenter: parent.verticalCenter
        color: context.muted
        font.pixelSize: context.textSize
        text: context.summary.replace(/[\r\n]+/g, " ")
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
}
