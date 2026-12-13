pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Item {
    id: context
    required property string summary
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
    Accessible.name: summary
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
        Accessible.name: qsTr("Loading earlier conversation")
    }
    Text {
        id: label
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
