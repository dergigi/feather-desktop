pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

RoundButton {
    id: button
    required property string stage
    required property string label
    required property string progressLabel
    required property color fill
    required property color focusColor
    required property int spinnerSize
    implicitHeight: implicitWidth
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0
    icon.source: stage ? "" : "qrc:/icons/send.svg"
    background: Rectangle {
        radius: height / 2
        color: button.fill
        opacity: button.down ? 0.75 : 1
        border.color: button.visualFocus ? button.focusColor : "transparent"
    }
    BusyIndicator {
        anchors.centerIn: parent
        width: button.spinnerSize
        height: width
        padding: 0
        running: !!button.stage
        Accessible.ignored: true
    }
    Accessible.name: stage === "signing" ? qsTr("Waiting for your signer…") : stage ? progressLabel : label
    ToolTip.visible: enabled && (hovered || visualFocus)
    ToolTip.text: label + "  Ctrl+Enter"
}
