pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl

Rectangle {
    id: card
    required property Item delegateItem
    required property var entry
    required property color accent
    required property Component heading
    property Component footer: null
    property string translated: ""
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
    radius: 20
    Accessible.role: Accessible.Button
    Accessible.description: entry.unresolved ? qsTr("Open referenced post") : ""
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
        spacing: 12
        Loader {
            width: parent.width
            sourceComponent: card.entry.unresolved ? missing : card.heading
            Component {
                id: missing
                Row {
                    id: placeholder
                    spacing: 12
                    // A relay refresh can replace the entry object without
                    // changing its target. Only a new article starts the clock.
                    readonly property string articleKey: card.entry.articleHint ? card.entry.key : ""
                    onArticleKeyChanged: {
                        if (articleKey) deadline.restart()
                        else deadline.stop()
                    }
                    Timer { id: deadline; interval: 12000 }
                    Item {
                        width: 20; height: 20
                        anchors.verticalCenter: parent.verticalCenter
                        BusyIndicator {
                            anchors.fill: parent
                            running: deadline.running
                            visible: running
                            Accessible.name: qsTr("Loading original…")
                        }
                        ControlsImpl.IconImage {
                            anchors.fill: parent
                            visible: !deadline.running
                            source: placeholder.articleKey ? "qrc:/icons/article.svg" : "qrc:/icons/chat.svg"
                            color: card.accent
                        }
                    }
                    Text {
                        width: Math.max(0, parent.width - 32)
                        anchors.verticalCenter: parent.verticalCenter
                        text: card.entry.name || ""
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: card.accent
                        font.pixelSize: card.unit
                    }
                }
            }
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
            active: !!card.entry.audio && (card.entry.kind === 1222 || card.entry.kind === 1244)
            visible: active
            sourceComponent: VoiceNote {
                note: card.translated ? Object.assign({}, card.entry, {title: card.translated}) : card.entry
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
                translated: card.translated
                note: card.entry
                unit: card.unit
            }
        }
        Loader {
            id: catalogView
            width: parent.width
            active: !!card.entry.catalog
            visible: active
            sourceComponent: Catalog {
                catalog: card.entry.catalog || ({})
                current: false
                expanded: false
                unit: card.unit
                onThread: card.activated()
                onProfile: key => card.profile(key)
                onGallery: (photos, index) => card.gallery(photos[index])
            }
        }
        Loader {
            width: parent.width
            active: !article.active && !quotedClaim.active && !catalogView.active && !!card.entry.parts?.length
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
                parts: card.translated ? backend.translatedParts(card.entry, card.translated) : card.entry.parts || []
                mentions: card.entry.mentions || ({})
                noteId: card.entry.id || ""
                controller: card.controller
                selected: card.selected
                onActivated: card.activated()
                onGallery: url => card.gallery(url)
                onNavigate: link => card.link(link)
            }
        }
        Loader {
            width: parent.width
            active: !!card.entry.photos?.length
            visible: active
            sourceComponent: Photos {
                viewport: card.controller.viewport
                delegateItem: card.delegateItem
                foreground: card.controller.available
                noteId: card.entry.id
                mediaInfo: card.entry.mediaInfo || ({})
                photos: card.entry.photos || []
                carousel: false
                onOpen: index => card.gallery(photos[index])
            }
        }
        Loader {
            width: parent.width
            active: !!card.entry.clip || (!!card.entry.audio && card.entry.kind !== 1222 && card.entry.kind !== 1244)
            visible: active
            sourceComponent: Clip {
                noteId: card.entry.id
                audioOnly: !card.entry.clip
                hls: !!card.entry.hls
                sourceUrl: card.entry.clip || card.entry.audio || ""
                description: card.entry.mediaInfo?.[sourceUrl]?.alt || ""
                declaredRatio: card.entry.videoRatio || 0
                artist: card.entry.name || ""
                avatar: card.entry.avatar ? backend.imageSource(card.entry.avatar) : ""
                poster: backend.imageSource(card.entry.poster || "")
                controller: card.controller
                selected: card.selected
            }
        }
        Loader {
            width: parent.width
            visible: active
            active: !!card.footer
            sourceComponent: card.footer
        }
    }
}
