pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: figure
    required property var editor
    required property var controller
    required property int index
    required property var card
    required property Component builder
    readonly property var entry: editor.figures[index] || ({})
    readonly property rect cursor: {
        if (!editor.contentHeight || !editor.width || index >= editor.positions.length)
            return Qt.rect(0, 0, 0, 0)
        return editor.positionToRectangle(editor.positions[index])
    }
    width: editor.figureWidth
    height: editor.heights[index] || 0
    x: Math.max(0, Math.min(editor.width - width, cursor.x))
    y: cursor.y + (cursor.height - height) / 2
    readonly property bool nearPage: {
        const view = controller.viewport
        if (!visible || !cursor.height || !view?.visible || !view.contentHeight) return false
        const top = mapToItem(view.contentItem, 0, 0).y - view.contentY
        return top < view.height * 2 && top + height > -view.height
    }
    Loader {
        id: quote
        width: figure.width
        y: 8
        readonly property var entry: figure.card
        active: !!entry && !!figure.builder && figure.nearPage
        sourceComponent: figure.builder
        function measure() {
            if (entry && item) figure.editor.measureCard(entry.key, height)
        }
        onHeightChanged: Qt.callLater(measure)
        onEntryChanged: Qt.callLater(measure)
        onLoaded: Qt.callLater(measure)
    }
    Accessible.role: card ? Accessible.Grouping : Accessible.Graphic
    Accessible.name: entry.alt || entry.url || ""
    Rectangle {
        anchors.fill: parent
        visible: figure.entry.quote === undefined && (picture.status !== Image.Ready || picture.implicitWidth <= 1)
        color: theme.light ? "#e1f2fc" : "#203846"
        radius: 8
        Text {
            anchors.centerIn: parent
            width: parent.width - 16
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            color: figure.editor.color
            text: figure.entry.alt || qsTr("Image")
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
    Image {
        id: picture
        anchors.fill: parent
        asynchronous: true
        sourceSize: Qt.size(1440, 1920)
        fillMode: Image.PreserveAspectFit
        source: figure.nearPage && figure.entry.url ? backend.imageSource(figure.entry.url) : ""
        visible: !animation.ready
        onStatusChanged: {
            if (status !== Image.Error && status !== Image.Ready) return
            const ratio = status === Image.Error || implicitWidth <= 1 ? 0 : implicitHeight / implicitWidth
            Qt.callLater(figure.editor.measure, figure.entry.url, ratio)
        }
    }
    GifOverlay {
        id: animation
        poster: picture
        playing: figure.nearPage && figure.controller.available && !figure.controller.fullscreen
    }
}
