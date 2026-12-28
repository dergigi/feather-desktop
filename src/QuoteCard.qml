pragma ComponentBehavior: Bound
import QtQuick

Rectangle {
    id: card
    required property Item delegateItem
    required property var entry
    required property color accent
    required property Component heading
    required property Component articleHeading
    property InvoicePayments invoicePayments
    property ListView invoiceView
    property Component footer: null
    property string translated: ""
    required property var controller
    required property bool selected
    required property real unit
    required property bool previews
    property bool carousel: false
    property string rememberedUrl: ""
    property string galleryNote: ""
    property string galleryUrl: ""
    signal photoSelected(string url)
    readonly property Photos pictures: media.firstPhoto >= 0 && media.firstPhoto < media.count
        ? (media.itemAt(media.firstPhoto) as Loader)?.item as Photos : null
    signal activated()
    signal navigate(string key)
    signal profile(string key)
    signal link(string url)
    signal openGallery(string url)
    signal textSelected(var row, var editor)
    signal contextHandled()
    signal contextRequested(var row, var editor, string link)
    signal copied()

    implicitHeight: excerpt.implicitHeight + 2 * excerpt.y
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
        x: article.active ? 24 : 16
        y: article.active ? 20 : 16
        width: parent.width - 2 * x
        spacing: 12
        Loader {
            width: parent.width
            sourceComponent: card.entry.unresolved ? missing : article.active ? card.articleHeading : card.heading
            Component {
                id: missing
                PendingQuote {
                    entry: card.entry
                    accent: card.accent
                    unit: card.unit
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
                surround: card.color
                note: card.translated ? Object.assign({}, card.entry, {title: card.translated}) : card.entry
                controller: card.controller
                selected: card.selected
                compact: !card.entry.expandedQuote
                unit: card.unit
                onGallery: url => card.openGallery(url)
            }
        }
        Loader {
            id: article
            width: parent.width
            active: card.entry.kind === 30023
            visible: active
            sourceComponent: ArticleSummary {
                surround: card.color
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
                surround: card.color
                catalog: card.entry.catalog || ({})
                current: false
                expanded: false
                unit: card.unit
                onThread: card.activated()
                onProfile: key => card.profile(key)
                onGallery: (photos, index) => card.openGallery(photos[index])
            }
        }
        Loader {
            width: parent.width
            active: !article.active && !quotedClaim.active && !catalogView.active && !!card.entry.parts?.length
            visible: active
            sourceComponent: LinkBody {
                invoicePayments: card.invoicePayments
                invoiceView: card.invoiceView
                surround: card.color
                onTextSelected: editor => card.textSelected(card.entry, editor)
                onContextHandled: card.contextHandled()
                onContextRequested: (editor, link) => card.contextRequested(card.entry, editor, link)
                onCopied: card.copied()
                previewLines: card.entry.expandedQuote ? 0 : 8
                interactiveFold: false
                unit: card.unit
                previews: card.previews
                parts: card.translated ? backend.translatedParts(card.entry, card.translated) : card.entry.parts || []
                mentions: card.entry.mentions || ({})
                noteId: card.entry.id || ""
                controller: card.controller
                selected: card.selected
                onActivated: card.activated()
                onGallery: url => card.openGallery(url)
                onNavigate: link => card.link(link)
            }
        }
        Repeater {
            id: media
            readonly property var blocks: {
                const note = card.entry
                if (article.active) return []
                if (note.blocks) return note.blocks
                const entries = []
                if (note.photos?.length) entries.push({type: "photo"})
                if (note.clip || (note.audio && note.kind !== 1222 && note.kind !== 1244))
                    entries.push({type: note.clip ? "video" : "audio", key: note.clip || note.audio,
                                  hls: note.hls, ratio: note.videoRatio, poster: note.poster})
                return entries
            }
            readonly property int firstPhoto: blocks.findIndex(block => block.type === "photo")
            model: blocks.length
            delegate: Loader {
                id: slot
                required property int index
                readonly property var block: media.blocks[index] || ({})
                width: excerpt.width
                active: !!block.type && !(card.carousel && block.type === "photo" && index !== media.firstPhoto)
                visible: active
                sourceComponent: block.type === "photo" ? photosFactory : clipFactory
                Component {
                    id: photosFactory
                    Photos {
                        surround: card.color
                        viewport: card.controller.viewport
                        delegateItem: card.delegateItem
                        foreground: card.controller.available
                        noteId: card.entry.id
                        mediaInfo: card.entry.mediaInfo || ({})
                        readonly property bool single: !card.carousel && slot.block.photoIndex !== undefined
                        photos: single ? [slot.block.key] : card.entry.photos || []
                        startIndex: single ? slot.block.photoIndex : 0
                        total: card.entry.photos?.length || 0
                        carousel: card.carousel
                        rememberedUrl: card.rememberedUrl
                        galleryNote: card.galleryNote
                        galleryUrl: card.galleryUrl
                        onSelected: url => card.photoSelected(url)
                        onOpen: at => card.openGallery(photos[at])
                    }
                }
                Component {
                    id: clipFactory
                    Clip {
                        surround: card.color
                        noteId: card.entry.id
                        audioOnly: slot.block.type === "audio"
                        hls: !!slot.block.hls
                        sourceUrl: slot.block.key || ""
                        description: card.entry.mediaInfo?.[sourceUrl]?.alt || ""
                        declaredRatio: slot.block.ratio || 0
                        artist: card.entry.name || ""
                        avatar: card.entry.avatar ? backend.imageSource(card.entry.avatar) : ""
                        poster: backend.imageSource(slot.block.poster || "")
                        controller: card.controller
                        selected: card.selected
                    }
                }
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
