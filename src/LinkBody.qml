pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "DocumentStyle.js" as DocumentStyle

Column {
    id: body
    required property var parts
    required property string noteId
    required property bool previews
    required property var controller
    required property bool selected
    required property real unit
    property color surround: theme.light ? "#ffffff" : "#10171c"
    property var mentions: ({})
    property var quotes: []
    property InvoicePayments invoicePayments
    property ListView invoiceView
    property Component quoteBuilder
    property int previewLines: 0
    property bool biography: false
    property bool hasCards: false
    property bool interactiveFold: true
    property bool expanded: false
    signal toggleRequested()
    function canToggleText() {
        for (let i = 0; i < segments.count; ++i)
            if (segments.earlier(i)?.canToggle) return true
        return false
    }
    function toggleText() { if (canToggleText()) toggleRequested() }
    property var selection: null
    readonly property string selectedText: selection?.plainSelection || ""
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal activated()
    signal copied()
    signal contextHandled()
    signal contextRequested(var editor, string link)
    signal textSelected(var editor)
    signal navigate(string link)
    function previewPhoto() {
        for (let i = 0; i < segments.count; ++i) {
            const url = segments.earlier(i)?.previewPhoto()
            if (url) return url
        }
        return ""
    }
    function openPreviewPhoto() {
        const url = previewPhoto()
        if (!url) return false
        body.gallery(url)
        return true
    }
    function firstLink() {
        for (let i = 0; i < segments.count; ++i) {
            const link = segments.earlier(i)?.firstLink()
            if (link) return link
        }
        return ""
    }
    signal gallery(string url)
    spacing: parts[0]?.highlight ? 12 : 8
    function credit(source) {
        const label = source.host || (source.key?.startsWith("30023:") ? qsTr("blog post") : qsTr("nostr post"))
        const link = '<a href="' + source.url.replace(/&/g, "&amp;").replace(/"/g, "&quot;") + '">' + label + '</a>'
        const credit = (source.host ? qsTr("Highlight from %1") : qsTr("Highlight from a %1")).arg(link)
        if (!source.profile) return credit
        return credit + qsTr(" by %1").arg('<a href="' + source.profile + '">' + source.name + '</a>')
    }
    onPreviewsChanged: if (!previews) {
        for (let i = 0; i < segments.count; ++i) {
            const item = segments.earlier(i)
            if (item) item.metadata = ({})
        }
    }

    Repeater {
        id: segments
        function earlier(i) { return itemAt(i) }
        model: body.parts.length
        delegate: Column {
            id: segment
            required property int index
            readonly property var part: body.parts[index] || ({})
            function previewPhoto() {
                const preview = card.item as PreviewCard
                return visible && card.height && preview?.type.startsWith("image/") ? preview.destination : ""
            }
            function firstLink() {
                if (!visible) return ""
                if (prose.visible) return backend.firstLink(prose.textDocument)
                const preview = card.item as PreviewCard
                return card.height && preview ? preview.published || preview.destination : ""
            }
            readonly property string key: JSON.stringify(part.reference || {})
            property var metadata: ({})
            readonly property string stream: part.direct || metadata.audio ||
                (metadata.mediaType?.startsWith("audio/") ? metadata.source || part.reference?.url : "") || ""
            readonly property bool repeated: {
                if (!stream) return false
                for (let i = 0; i < index; ++i) {
                    if (segments.earlier(i)?.stream.split("#")[0] === stream.split("#")[0]) return true
                }
                return false
            }
            width: body.width
            visible: !repeated
            readonly property bool canToggle: prose.visible && prose.hasButton
            onKeyChanged: metadata = ({})
            spacing: part.highlight ? 12 : 0
            Rectangle {
                visible: segment.part.highlight === "passage" && segment.index > 0
                height: 1
                width: segment.width
                color: theme.light ? "#cad5dc" : "#374650"
            }
            Loader {
                id: invoiceLoader
                width: segment.width
                active: !!body.invoicePayments && !!segment.part.invoice
                visible: active
                sourceComponent: InvoiceCard {
                    invoice: segment.part.invoice || ({})
                    payments: body.invoicePayments
                    noteId: body.noteId
                    inView: !!body.invoiceView?.visible && !body.invoiceView.moving
                    Connections {
                        target: body.invoiceView
                        enabled: body.invoicePayments?.reviewer === invoiceLoader.item
                        function onContentYChanged() { body.invoicePayments.cancel() }
                        function onCurrentIndexChanged() { body.invoicePayments.cancel() }
                    }
                }
            }
            TextEdit {
                id: prose
                width: segment.width
                readOnly: true
                selectByMouse: true
                activeFocusOnTab: text.includes("href=")
                readonly property string ownerId: body.noteId
                Accessible.description: activeFocusOnTab ? qsTr("Ctrl+C copies the link at the cursor") : ""
                function linkAtCursor() {
                    const r = positionToRectangle(cursorPosition)
                    return linkAt(r.x + 1, r.y + r.height / 2) || linkAt(r.x - 1, r.y + r.height / 2)
                }
                function copyLink(link) {
                    if (!link) return
                    backend.copySelection(link)
                    body.copied()
                }
                wrapMode: TextEdit.Wrap
                color: segment.part.highlight === "credit" ? (theme.light ? "#647582" : "#a8bac6")
                    : theme.light ? "#293945" : "#e5edf2"
                selectionColor: body.blue
                selectedTextColor: theme.light ? "#ffffff" : "#10171c"
                textFormat: TextEdit.RichText
                font.pixelSize: body.unit * (segment.part.highlight === "credit" ? 0.8
                    : segment.part.highlight === "comment" ? 0.875 : 1)
                readonly property int box: Math.round(body.unit * 1.5)
                property var failed: []
                readonly property var matches: (segment.part.emoji || []).filter(e => !failed.includes(e.url))
                readonly property var figures: segment.part.figures || []
                property var ratios: ({})
                property var cardHeights: ({})
                onOwnerIdChanged: { ratios = ({}); cardHeights = ({}) }
                function measureCard(key, pixels) {
                    const h = Math.ceil(pixels)
                    if (!key || h <= 0 || cardHeights[key] === h || !body.quotes.some(q => q.key === key)) return
                    cardHeights = Object.assign({}, cardHeights, {[key]: h})
                }
                function measure(url, ratio) {
                    if (url && ratios[url] !== ratio && figures.some(f => f.url === url))
                        ratios = Object.assign({}, ratios, {[url]: ratio})
                }
                readonly property int figureWidth: Math.max(1, Math.floor(width) - 2)
                readonly property var heights: figures.map(f => f.quote !== undefined
                    ? (cardHeights[body.quotes[f.quote]?.key] || 112) + 16
                    : Math.max(56,
                    Math.round(figureWidth * Math.min(1.6, ratios[f.url] ?? 0.625))))
                readonly property var positions: (matches.length || figures.length) && text
                    ? backend.emojiPositions(textDocument).slice(0, hasButton ? -1 : undefined) : []
                readonly property string plainSelection: {
                    let result = String(selectedText)
                    if (!result) return ""
                    if (hasButton && selectionEnd === length) result = result.slice(0, -1).trimEnd()
                    for (let i = positions.length - 1; i >= 0; --i) {
                        const at = positions[i] - selectionStart
                        const label = matches[i]?.code || figures[i]?.alt || figures[i]?.url
                        if (at >= 0 && at < selectionEnd - selectionStart && label)
                            result = result.slice(0, at) + label + result.slice(at + 1)
                    }
                    return result
                }
                Keys.onShortcutOverride: event => {
                    if (event.key === Qt.Key_Escape && selectedText) event.accepted = true
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape && selectedText) {
                        deselect()
                        event.accepted = true
                    } else if (event.matches(StandardKey.Copy)) {
                        if (selectedText) {
                            if (!hasButton && !positions.length) return
                            if (plainSelection) backend.copySelection(plainSelection)
                            event.accepted = true
                        } else {
                            const link = linkAtCursor()
                            if (link) {
                                copyLink(link)
                                event.accepted = true
                            }
                        }
                    } else if (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier) {
                        body.contextHandled()
                        body.contextRequested(prose, linkAtCursor())
                        event.accepted = true
                    }
                }
                readonly property string original: invoiceLoader.active ? "" : segment.part.highlight
                    ? "<style>a {color:" + body.blue + ";} .gold {background-color:"
                        + (theme.light ? "#fcf2d1" : "#554f37") + ";} code {font-family:monospace;}</style>"
                        + (segment.part.highlight === "credit" ? body.credit(segment.part.source)
                            : "<p style='white-space:pre-wrap;line-height:150%;margin:0'>" + segment.part.rich + "</p>")
                    : segment.part.markdown
                    ? DocumentStyle.render(segment.part.rich, body.unit, body.blue, theme.light, figureWidth, heights)
                    : segment.part.rich || (segment.part.text ?
                    backend.format(segment.part.text, body.blue, body.mentions, matches, box, segment.part.indexed || ({})) : "")
                readonly property string folded: body.previewLines && !segment.part.rich && original
                    ? backend.foldText(original, font, width, body.previewLines, body.expanded, body.interactiveFold, body.hasCards) : ""
                readonly property bool hasButton: body.interactiveFold && !!folded
                text: folded || original
                visible: !!text && !card.height
                ToolButton {
                    id: chevron
                    visible: prose.hasButton
                    width: 24
                    height: 24
                    padding: 2
                    focusPolicy: Qt.NoFocus
                    readonly property rect cursor: visible && prose.text && prose.width && prose.contentHeight && prose.length
                        ? prose.positionToRectangle(prose.length - 1) : Qt.rect(0, 0, 0, 0)
                    x: Math.max(0, Math.min(prose.width - width, cursor.x))
                    y: cursor.y + (cursor.height - height) / 2
                    icon.source: "qrc:/icons/expand.svg"
                    icon.width: 20
                    icon.height: 20
                    icon.color: body.blue
                    rotation: body.expanded ? 180 : 0
                    background: Rectangle { radius: 12; color: chevron.hovered ? Qt.alpha(body.blue, 0.15) : "transparent" }
                    Accessible.name: body.biography
                        ? (body.expanded ? qsTr("Collapse biography") : qsTr("Expand biography"))
                        : (body.expanded ? qsTr("Collapse note") : qsTr("Expand note"))
                    ToolTip.text: Accessible.name
                    ToolTip.delay: 450
                    ToolTip.visible: hovered
                    onClicked: body.toggleText()
                }
                onSelectedTextChanged: if (selectedText) {
                    body.selection = prose
                    body.textSelected(prose)
                }
                onLinkActivated: link => { if (!press.suppressed) body.navigate(link) }
                Repeater {
                    id: illustrations
                    model: prose.figures.length
                    delegate: DocumentFigure {
                        editor: prose
                        controller: body.controller
                        card: body.quotes[entry.quote] || null
                        builder: body.quoteBuilder
                    }
                }
                Repeater {
                    model: prose.matches.length ? prose.positions.length : 0
                    delegate: Item {
                        id: symbol
                        required property int index
                        readonly property var entry: prose.matches[index] || ({})
                        readonly property rect cursor: {
                            // Recompute after reflow, including live window resizing.
                            if (!prose.width || !prose.contentHeight || index >= prose.positions.length)
                                return Qt.rect(0, 0, 0, 0)
                            return prose.positionToRectangle(prose.positions[index])
                        }
                        width: prose.box; height: width
                        x: cursor.x
                        y: cursor.y + (cursor.height - height) / 2
                        Accessible.name: entry.code || ""
                        Accessible.role: Accessible.Graphic
                        Text {
                            anchors.centerIn: parent
                            visible: icon.status !== Image.Ready
                            text: "…"
                            color: prose.color
                            font: prose.font
                        }
                        RemoteImage {
                            id: icon
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            sourceSize: Qt.size(prose.box * 2, prose.box * 2)
                            visible: !animation.ready
                            requestUrl: symbol.visible && symbol.entry.url ? backend.imageSource(symbol.entry.url) : ""
                            onExhaustedChanged: if (exhausted) Qt.callLater(restore, symbol.entry.url)
                            function restore(url) {
                                if (!exhausted) return
                                if (url && symbol.entry.url === url && !prose.failed.includes(url))
                                    prose.failed = [...prose.failed, url]
                            }
                        }
                        GifOverlay {
                            id: animation
                            poster: icon
                            playing: {
                                const viewport = body.controller.viewport
                                if (!body.controller.available || body.controller.fullscreen || !viewport?.visible
                                    || !viewport.contentHeight || !symbol.cursor.height) return false
                                const top = symbol.mapToItem(viewport.contentItem, 0, 0).y - viewport.contentY
                                return top < viewport.height && top + symbol.height > 0
                            }
                        }
                    }
                }
                function figureAt(point) {
                    for (let i = 0; i < illustrations.count; ++i) {
                        const figure = illustrations.itemAt(i)
                        if (figure && figure.contains(figure.mapFromItem(prose, point))) return figures[i]
                    }
                    return null
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: point => {
                        if (prose.figureAt(point.position)?.quote !== undefined) return
                        body.contextHandled()
                        body.contextRequested(prose, prose.linkAt(point.position.x, point.position.y))
                    }
                }
                TapHandler {
                    id: press
                    // A passive grab lets the text editor select prose and the
                    // list steal a drag. TextEdit emits linkActivated separately.
                    gesturePolicy: TapHandler.DragThreshold
                    property string initial: ""
                    property bool suppressed: false
                    onPressedChanged: if (pressed) {
                        suppressed = prose.figureAt(point.position)?.quote !== undefined
                        initial = suppressed ? "" : prose.linkAt(point.position.x, point.position.y)
                    }
                    onCanceled: suppressed = true
                    onTapped: point => {
                        if (suppressed || initial) return
                        if (chevron.visible && chevron.contains(chevron.mapFromItem(prose, point.position))) return
                        const entry = prose.figureAt(point.position)
                        if (entry) {
                            if (entry.url) body.gallery(entry.url)
                            return
                        }
                        if (!prose.linkAt(point.position.x, point.position.y) && !prose.selectedText) {
                            if (body.biography) body.toggleText()
                            else body.activated()
                        }
                    }
                }
            }
            Loader {
                id: card
                width: segment.width
                active: !!segment.part.reference && (body.previews || !segment.part.text)
                sourceComponent: PreviewCard {
                    id: view
                    surround: body.surround
                    noteId: body.noteId
                    reference: segment.part.reference || ({})
                    property bool exposed: false
                    youtubePoster: body.previews && exposed ? segment.part.youtubePoster || "" : ""
                    metadata: segment.metadata
                    audioUrl: segment.repeated ? "" : segment.stream
                    controller: body.controller
                    selected: body.selected
                    original: segment.part.text || ""
                    onCopied: body.copied()
                    onContextHandled: body.contextHandled()
                    onThread: body.activated()
                    onGallery: url => body.gallery(url)

                    property int token: 0
                    property double retryAt: 0
                    readonly property string requestKey: segment.key
                    // A neighboring column can scroll without becoming active.
                    property ListView viewport: null
                    function cancel() {
                        if (token) backend.cancelPreview(token)
                        token = 0
                    }
                    function schedule() {
                        if (!body.previews || !visible || !body.controller.available) cancel()
                        else if (token || Date.now() >= retryAt) settle.start()
                    }
                    onRequestKeyChanged: {
                        cancel()
                        exposed = false
                        retryAt = 0
                        schedule()
                    }
                    Component.onCompleted: {
                        let item = parent
                        while (item && !(item instanceof ListView)) item = item.parent
                        viewport = item || body.controller.viewport
                        schedule()
                    }
                    Component.onDestruction: cancel()
                    onVisibleChanged: schedule()
                    Connections {
                        target: body
                        function onPreviewsChanged() { view.retryAt = 0; view.schedule() }
                    }
                    Timer {
                        id: settle
                        interval: 120
                        onTriggered: {
                            if (!body.previews || !view || !view.visible || !body.controller.available) return
                            if (!view.viewport) return
                            const y = segment.mapToItem(view.viewport, 0, 0).y
                            if (y >= view.viewport.height || y + segment.height < 0) view.cancel()
                            else if (!view.token && Date.now() >= view.retryAt && !segment.part.direct) {
                                view.exposed = true
                                view.token = backend.watchPreview(view.reference)
                            }
                        }
                    }
                    Connections {
                        target: body.controller
                        function onAvailableChanged() { view.schedule() }
                    }
                    Connections {
                        target: view.viewport
                        function onContentYChanged() { view.schedule() }
                        function onHeightChanged() { view.schedule() }
                        function onContentHeightChanged() { view.schedule() }
                    }
                    Connections {
                        target: backend
                        function onPreviewReady(id, result) {
                            if (!view || id !== view.token) return
                            view.token = 0
                            view.retryAt = Object.keys(result).length ? Infinity : Date.now() + 300000
                            if (body.previews && result.mediaType && result.source && view.reference.url && !view.reference.id)
                                backend.rememberMedia(view.reference.url, result.source, result.mediaType)
                            segment.metadata = result
                        }
                    }
                }
            }
        }
    }
}
