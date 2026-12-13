import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Column {
    id: root
    required property var catalog
    required property bool expanded
    readonly property bool app: !!catalog.app
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    property real unit: 16
    signal profile(string key)
    signal thread(string id)
    signal gallery(var photos, int index)
    spacing: expanded && app ? 16 : 8

    RowLayout {
        width: root.width
        spacing: 16
        ToolButton {
            id: logo
            visible: root.app
            Layout.preferredHeight: root.expanded ? 80 : 56
            Layout.preferredWidth: Layout.preferredHeight
            Accessible.name: root.expanded ? qsTr("Open publisher profile") : root.catalog.title || ""
            ToolTip.visible: hovered && root.expanded
            ToolTip.text: Accessible.name
            icon.source: iconImage.status === Image.Ready && iconImage.implicitWidth > 1 ? "" : "icons/apps.svg"
            icon.color: root.blue
            icon.width: 32
            icon.height: 32
            background: Rectangle {
                radius: 16
                color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, logo.hovered ? 0.1 : 0.04)
            }
            Image {
                id: iconImage
                anchors.fill: parent
                source: logo.visible && root.catalog.icon ? backend.imageSource(root.catalog.icon) : ""
                asynchronous: true
                sourceSize: Qt.size(160,160)
                fillMode: Image.PreserveAspectFit
            }
            onClicked: root.expanded ? root.profile(root.catalog.author) : root.thread(root.catalog.id)
        }
        Column {
            Layout.fillWidth: true
            spacing: 6
            Text {
                width: parent.width
                text: root.catalog.title || ""
                textFormat: Text.PlainText
                color: root.ink
                font.pixelSize: root.unit * (root.expanded && root.app ? 1.4 : 1.05)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                maximumLineCount: root.expanded ? 4 : 1
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: root.app && !!text
                text: root.expanded ? root.catalog.identifier || "" : root.catalog.summary || ""
                textFormat: Text.PlainText
                font.pixelSize: root.unit * (root.expanded ? 0.8 : 0.91)
                color: root.muted
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            TapHandler {
                enabled: !root.expanded
                onTapped: root.thread(root.catalog.id)
            }
        }
    }

    Text {
        width: root.width
        visible: root.expanded && root.app && !!text
        text: root.catalog.summary || ""
        textFormat: Text.PlainText
        color: root.ink
        font.pixelSize: root.unit
        wrapMode: Text.Wrap
    }

    ListView {
        id: strip
        width: root.width
        height: root.app ? 308 : 56
        visible: count > 0
        clip: true
        orientation: ListView.Horizontal
        spacing: root.app ? 12 : 0
        boundsBehavior: Flickable.StopAtBounds
        model: root.app ? (root.expanded ? root.catalog.screenshots || [] : []) : root.catalog.emojis || []
        ScrollBar.horizontal: ScrollBar {}
        delegate: AbstractButton {
            id: tile
            required property int index
            required property var modelData
            width: root.app ? 160 : 48
            height: root.app ? 300 : 48
            readonly property string url: root.app ? modelData : modelData.image
            Accessible.name: root.app ? qsTr("%1 screenshot %2").arg(root.catalog.title).arg(index + 1) : modelData.code
            ToolTip.text: Accessible.name
            ToolTip.visible: hovered
            ToolTip.delay: 400
            background: Rectangle {
                radius: root.app ? 16 : 24
                color: Qt.rgba(root.blue.r, root.blue.g, root.blue.b, tile.hovered || tile.visualFocus ? 0.18 : root.app ? 0.05 : 0)
            }
            contentItem: Item {
                Image {
                    id: picture
                    anchors.centerIn: parent
                    width: root.app ? parent.width : 32
                    height: root.app ? parent.height : 32
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    sourceSize: Qt.size(width * 2, height * 2)
                    source: tile.url ? backend.imageSource(tile.url) : ""
                }
                Text {
                    anchors.centerIn: parent
                    visible: picture.status === Image.Error
                    width: parent.width
                    color: root.muted
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    text: tile.Accessible.name
                }
            }
            onClicked: root.gallery(root.app ? root.catalog.screenshots : root.catalog.emojis.map(item => item.image), index)
        }
    }

    component Link: ToolButton {
        required property string destination
        visible: !!destination
        palette.buttonText: root.blue
        ToolTip.visible: hovered
        ToolTip.text: destination
        ToolTip.delay: 350
        onClicked: if (destination.startsWith("https://")) Qt.openUrlExternally(destination)
    }
    Flow {
        width: root.width
        visible: root.app && root.expanded
        spacing: 6
        Link { text: qsTr("Zapstore ↗"); destination: root.catalog.zapstore || "" }
        Link { text: qsTr("Website ↗"); destination: root.catalog.website || "" }
        Link { text: qsTr("Source ↗"); destination: root.catalog.repository || "" }
        Text {
            visible: !!text
            height: 44
            width: Math.min(implicitWidth, root.width)
            verticalAlignment: Text.AlignVCenter
            color: root.muted
            font.pixelSize: root.unit * 0.8
            textFormat: Text.PlainText
            elide: Text.ElideRight
            text: root.catalog.license || ""
        }
    }
}
