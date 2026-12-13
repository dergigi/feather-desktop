pragma ComponentBehavior: Bound
import QtQuick

Rectangle {
    id: card
    required property var entry
    required property Component heading
    required property var controller
    required property bool selected
    required property real unit
    required property bool previews
    signal activated()
    signal navigate(string key)
    signal profile(string key)
    signal link(string url)
    signal gallery(string url)
    signal textSelected(var row, var editor)
    signal contextHandled()
    signal contextRequested(var row, var editor, string link)
    signal copied()

    implicitHeight: excerpt.implicitHeight + 28
    radius: 16
    Accessible.role: Accessible.Button
    Accessible.name: [entry.name, entry.title, entry.text !== entry.title ? entry.text : ""].filter(Boolean).join(" ")
    Accessible.onPressAction: activated()

    // Handle blank space behind the interactive header, text and media.
    MouseArea {
        anchors.fill: parent
        onClicked: card.activated()
    }
    Column {
        id: excerpt
        x: 16; y: 14
        width: parent.width - 32
        spacing: 6
        Loader {
            width: parent.width
            sourceComponent: card.heading
        }
        Loader {
            id: quotedClaim
            width: parent.width
            active: !!card.entry.attestation
            visible: active
            sourceComponent: AttestationCard {
                note: card.entry
                compact: true
                controller: card.controller
                unit: card.unit
                onActivated: card.activated()
                onNavigate: key => card.navigate(key)
                onProfile: key => card.profile(key)
                onLink: url => card.link(url)
                onTextSelected: (row, editor) => card.textSelected(row, editor)
                onContextHandled: card.contextHandled()
                onContextRequested: (row, editor, link) => card.contextRequested(row, editor, link)
                onCopied: card.copied()
            }
        }
        Loader {
            width: parent.width
            active: !!card.entry.audio
            visible: active
            sourceComponent: VoiceNote {
                note: card.entry
                controller: card.controller
                selected: card.selected
                compact: true
                unit: card.unit
                onGallery: url => card.gallery(url)
            }
        }
        Loader {
            id: article
            width: parent.width
            active: card.entry.kind === 30023
            visible: active
            sourceComponent: ArticleSummary {
                note: card.entry
                unit: card.unit
            }
        }
        Loader {
            width: parent.width
            active: !article.active && !quotedClaim.active
            visible: active
            sourceComponent: LinkBody {
                onTextSelected: editor => card.textSelected(card.entry, editor)
                onContextHandled: card.contextHandled()
                onContextRequested: (editor, link) => card.contextRequested(card.entry, editor, link)
                onCopied: card.copied()
                previewLines: 8
                interactiveFold: false
                unit: card.unit
                previews: card.previews
                parts: card.entry.parts || []
                mentions: card.entry.mentions || ({})
                noteId: card.entry.id || ""
                controller: card.controller
                selected: card.selected
                onActivated: card.activated()
                onGallery: url => card.gallery(url)
                onNavigate: link => card.link(link)
            }
        }
    }
}
