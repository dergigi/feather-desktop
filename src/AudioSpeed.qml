pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

ToolButton {
    id: button
    required property var controller
    text: Number(controller.audioRate.toFixed(2)) + "×"
    font.capitalization: Font.MixedCase
    font.pixelSize: 13
    Material.foreground: theme.light ? "#2479a9" : "#79c4f2"
    Accessible.name: qsTr("Playback speed %1").arg(text)
    ToolTip.text: qsTr("Change audio speed (Ctrl+Shift+Space)")
    ToolTip.visible: hovered && !controller.choosingSpeed
    ToolTip.delay: 450
    onClicked: controller.openSpeeds(button)
}
