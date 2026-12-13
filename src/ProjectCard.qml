pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

ItemDelegate {
    id: card
    required property var project
    required property real unit
    signal open()
    readonly property color accent: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    padding: 24
    focusPolicy: Qt.NoFocus
    Accessible.name: qsTr("Open project") + " " + (project.title || "")
    Accessible.description: project.url || ""
    ToolTip.text: project.url || ""
    ToolTip.visible: hovered && !!project.url
    ToolTip.delay: 450
    onClicked: open()

    contentItem: RowLayout {
        spacing: 16
        ControlsImpl.IconImage {
            Layout.alignment: Qt.AlignTop
            source: "qrc:/icons/project-code.svg"
            sourceSize: Qt.size(24, 24)
            color: card.accent
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 8
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: card.project.title || ""
                textFormat: Text.PlainText
                color: card.ink
                font.pixelSize: card.unit
                font.weight: Font.Medium
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: !!text
                text: card.project.description || ""
                textFormat: Text.PlainText
                color: card.ink
                font.pixelSize: card.unit * 0.875
                lineHeight: 1.18
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
        }
        ControlsImpl.IconImage {
            Layout.alignment: Qt.AlignTop
            visible: !!card.project.url
            source: "qrc:/icons/external.svg"
            sourceSize: Qt.size(20, 20)
            color: card.accent
        }
    }
}
