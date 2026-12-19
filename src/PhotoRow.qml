pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Item {
    id: row
    required property ListView viewport
    required property Item delegateItem
    required property var tiles
    required property bool foreground
    required property color accent
    required property color wash
    required property int highlighted
    signal open(int column)
    required property int columns
    readonly property real side: Math.floor((width - 4) / columns) - 4
    implicitHeight: side + 4
    Repeater {
        model: row.tiles.length
        delegate: AbstractButton {
            id: tile
            required property int index
            readonly property var modelData: row.tiles[index] || ({note: {}, url: ""})
            width: row.side
            height: width
            x: 4 + index * (width + 4)
            y: 2
            clip: true
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Photo by %1").arg(modelData.note.name)
            Accessible.description: modelData.note.mediaInfo?.[modelData.url]?.alt || ""
            Accessible.selected: row.highlighted === index
            onClicked: row.open(index)
            background: Rectangle { color: row.wash }
            contentItem: Item {
                RemoteImage {
                    id: thumbnail
                    anchors.fill: parent
                    readonly property string original: backend.imageSource(tile.modelData.url)
                    requestUrl: original ? original + "/grid" : ""
                    retryEnabled: row.foreground && tile.visible
                    sourceSize: Qt.size(256, 256)
                    fillMode: Image.PreserveAspectCrop
                    visible: !animation.ready
                }
                GifOverlay {
                    id: animation
                    poster: thumbnail
                    playing: row.foreground && row.delegateItem.y < row.viewport.contentY + row.viewport.height
                        && row.delegateItem.y + row.height > row.viewport.contentY
                }
                Image {
                    visible: thumbnail.exhausted
                    anchors.centerIn: parent
                    source: "icons/photo.svg"
                    opacity: 0.6
                }
                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.color: row.accent
                    border.width: row.highlighted === tile.index ? 3 : tile.hovered ? 1 : 0
                }
            }
        }
    }
}
