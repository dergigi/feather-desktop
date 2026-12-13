pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Column {
    id: view
    required property var podcast
    signal profile(string key)
    signal thread(string id)
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    spacing: 8

    RowLayout {
        width: view.width
        visible: !!view.podcast?.reaction
        spacing: 8
        ControlsImpl.IconImage {
            source: "qrc:/icons/heart.svg"
            sourceSize: Qt.size(18, 18)
            color: view.blue
        }
        Text {
            Layout.fillWidth: true
            color: view.muted
            textFormat: Text.PlainText
            elide: Text.ElideRight
            text: !view.podcast?.emoji || view.podcast.emoji === "+" ? qsTr("Liked") : view.podcast.emoji
            font.weight: Font.Medium
        }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Open profile")
        Accessible.onPressAction: view.profile(view.podcast.author)
        TapHandler { onTapped: view.profile(view.podcast.author) }
    }
    Repeater {
        model: view.podcast?.items || []
        delegate: Rectangle {
            id: card
            required property var modelData
            width: view.width
            height: line.implicitHeight + 16
            radius: 12
            color: theme.light ? "#f0f9ff" : "#172d3a"
            RowLayout {
                id: line
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                ItemDelegate {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: Math.max(48, details.implicitHeight)
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    Accessible.name: title.text + " " + identifier.text
                    onClicked: view.thread(view.podcast.id)
                    contentItem: RowLayout {
                        spacing: 12
                        ControlsImpl.IconImage {
                            source: "qrc:/icons/podcast.svg"
                            sourceSize: Qt.size(24, 24)
                            color: view.blue
                        }
                        ColumnLayout {
                            id: details
                            Layout.fillWidth: true
                            spacing: 3
                            Text {
                                id: title
                                Layout.fillWidth: true
                                color: view.ink
                                text: card.modelData.episode ? qsTr("Podcast episode") : qsTr("Podcast")
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Text {
                                id: identifier
                                Layout.fillWidth: true
                                text: card.modelData.id.replace(/^podcast:(item:)?guid:/, "")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: view.muted
                                font.pixelSize: 12
                            }
                        }
                    }
                }
                ToolButton {
                    visible: !!card.modelData.url
                    Layout.preferredHeight: 48
                    Layout.preferredWidth: 48
                    focusPolicy: Qt.NoFocus
                    text: "↗"
                    font.pixelSize: 21
                    Accessible.name: qsTr("Open podcast source")
                    ToolTip.visible: hovered
                    ToolTip.text: card.modelData.url
                    onClicked: Qt.openUrlExternally(card.modelData.url)
                }
                ToolButton {
                    Layout.preferredWidth: 48
                    Layout.preferredHeight: 48
                    focusPolicy: Qt.NoFocus
                    icon.source: "qrc:/icons/copy.svg"
                    icon.color: view.blue
                    Accessible.name: qsTr("Copy podcast identifier")
                    ToolTip.visible: hovered || copied.running
                    ToolTip.text: copied.running ? qsTr("Copied") : Accessible.name
                    onClicked: {
                        source.selectAll()
                        source.copy()
                        source.deselect()
                        copied.restart()
                    }
                    Timer { id: copied; interval: 1100 }
                    TextEdit {
                        id: source
                        visible: false
                        readOnly: true
                        textFormat: TextEdit.PlainText
                        text: card.modelData.id
                    }
                }
            }
        }
    }
}
