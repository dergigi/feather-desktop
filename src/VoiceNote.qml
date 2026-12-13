pragma ComponentBehavior: Bound
import QtQuick

Column {
    id: voice
    property color surround: theme.light ? "#ffffff" : "#10171c"
    required property var note
    required property var controller
    required property bool selected
    required property bool compact
    required property real unit
    signal gallery(string url)
    spacing: 8

    Image {
        id: artwork
        width: voice.width
        height: 180
        visible: !!voice.note.poster && !(status === Image.Error || (status === Image.Ready && implicitWidth <= 1))
        source: voice.note.poster ? backend.imageSource(voice.note.poster) : ""
        asynchronous: true
        sourceSize: Qt.size(1200, 900)
        fillMode: Image.PreserveAspectCrop
        clip: true
        MediaCorners { surround: voice.surround; radius: 16 }
        Accessible.name: voice.note.title || qsTr("Voice note artwork")
        Accessible.role: Accessible.Button
        Accessible.onPressAction: voice.gallery(voice.note.poster)
        TapHandler { onTapped: voice.gallery(voice.note.poster) }
    }
    Text {
        width: voice.width
        visible: !!text
        text: voice.note.title || ""
        textFormat: Text.PlainText
        color: theme.light ? "#293945" : "#e5edf2"
        font.pixelSize: voice.unit
        font.weight: Font.Medium
        maximumLineCount: voice.compact ? 3 : 2147483647
        wrapMode: Text.Wrap
        elide: Text.ElideRight
    }
    Clip {
        width: voice.width
        controller: voice.controller
        selected: voice.selected
        noteId: voice.note.id
        sourceUrl: voice.note.audio || ""
        audioOnly: true
        waveform: voice.note.waveform || []
        durationMs: voice.note.durationMs || 0
        poster: artwork.source.toString()
        avatar: voice.note.avatar ? backend.imageSource(voice.note.avatar) : ""
        title: voice.note.title || qsTr("Voice note")
        artist: voice.note.name || ""
    }
}
