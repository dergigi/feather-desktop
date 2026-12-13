pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Column {
    id: summary
    property color surround: theme.light ? "#ffffff" : "#10171c"
    required property var note
    required property real unit
    property string translated: ""
    spacing: 12

    Loader {
        width: summary.width
        visible: active
        active: !!summary.note.recipe && !!summary.note.photo
        sourceComponent: ArticleCover { surround: summary.surround; note: summary.note; reader: false; unit: summary.unit }
    }
    RowLayout {
        width: parent.width
        visible: !summary.note.recipe || !summary.note.photo
        spacing: 16
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: summary.note.title || ""
                font.pixelSize: summary.unit * (summary.note.recipe ? 1.375 : 1.125)
                font.weight: Font.Medium
                color: theme.light ? "#293945" : "#e5edf2"
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: !!text && !summary.note.recipe
                text: summary.translated || summary.note.text || ""
                textFormat: Text.PlainText
                font.pixelSize: summary.unit
                lineHeight: 1.18
                color: theme.light ? "#647582" : "#a8bac6"
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
        Image {
            visible: !!summary.note.photo
            source: visible ? backend.imageSource(summary.note.photo) : ""
            asynchronous: true
            sourceSize: Qt.size(256, 256)
            Layout.preferredWidth: 88
            Layout.preferredHeight: 88
            Layout.alignment: Qt.AlignTop
            clip: true
            fillMode: Image.PreserveAspectCrop
            MediaCorners { surround: summary.surround }
        }
    }
    RecipeDetails {
        width: summary.width
        visible: hasDetails
        note: summary.note
        reader: false
        unit: summary.unit
    }
}
