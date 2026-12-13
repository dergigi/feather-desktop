pragma ComponentBehavior: Bound
import QtQuick

Column {
    id: body
    required property var parts
    required property string noteId
    required property bool previews
    required property var controller
    required property bool selected
    required property real unit
    property var mentions: ({})
    property var selection: null
    readonly property string selectedText: selection?.selectedText || ""
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal activated()
    signal navigate(string link)
    signal gallery(string url)
    spacing: 8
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
            onKeyChanged: metadata = ({})
            TextEdit {
                id: prose
                width: segment.width
                readOnly: true
                selectByMouse: true
                activeFocusOnTab: false
                wrapMode: TextEdit.Wrap
                color: theme.light ? "#293945" : "#e5edf2"
                selectionColor: body.blue
                selectedTextColor: theme.light ? "#ffffff" : "#10171c"
                textFormat: TextEdit.RichText
                font.pixelSize: body.unit
                text: segment.part.rich || (segment.part.text ?
                    backend.format(segment.part.text, body.blue, body.mentions) : "")
                visible: !!text && !card.height
                onSelectedTextChanged: if (selectedText) body.selection = prose
                onLinkActivated: link => body.navigate(link)
                TapHandler {
                    onTapped: point => {
                        if (!prose.linkAt(point.position.x, point.position.y) && !prose.selectedText)
                            body.activated()
                    }
                }
            }
            Loader {
                id: card
                width: segment.width
                active: !!segment.part.reference && (body.previews || !segment.part.text)
                sourceComponent: PreviewCard {
                    id: view
                    noteId: body.noteId
                    reference: segment.part.reference || ({})
                    metadata: segment.metadata
                    audioUrl: segment.repeated ? "" : segment.stream
                    controller: body.controller
                    selected: body.selected
                    onThread: body.activated()
                    onGallery: url => body.gallery(url)

                    property int token: 0
                    property double retryAt: 0
                    readonly property string requestKey: segment.key
                    readonly property var viewport: body.controller.viewport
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
                        retryAt = 0
                        schedule()
                    }
                    Component.onCompleted: schedule()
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
                            const y = segment.mapToItem(view.viewport, 0, 0).y
                            if (y >= view.viewport.height || y + segment.height < 0) view.cancel()
                            else if (!view.token && Date.now() >= view.retryAt && !segment.part.direct)
                                view.token = backend.watchPreview(view.reference)
                        }
                    }
                    Connections {
                        target: body.controller
                        function onAvailableChanged() { view.schedule() }
                    }
                    Connections {
                        target: body.controller.viewport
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
                            segment.metadata = result
                        }
                    }
                }
            }
        }
    }
}
