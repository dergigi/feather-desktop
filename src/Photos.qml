import QtQuick
import QtQuick.Controls
import QtQuick.Effects

Item {
    id: album
    required property var photos
    required property string noteId
    required property bool carousel
    required property ListView viewport
    required property Item delegateItem
    required property bool foreground
    property var mediaInfo: ({})
    property int startIndex: 0
    property int total: count
    property string rememberedUrl: ""
    signal selected(string url)
    property string galleryNote: ""
    property string galleryUrl: ""
    property int currentIndex: 0
    signal open(int index)
    readonly property int count: photos?.length || 0
    readonly property bool paging: carousel && count > 1
    property string selectedUrl: ""
    property string lastId: ""
    visible: count > 0
    implicitHeight: paging ? pages.height + dots.height : stack.implicitHeight
    height: implicitHeight

    function choose(index, interactive = true) {
        if (index < 0 || index >= count) return
        selectedUrl = photos[index]
        currentIndex = index
        if (paging) pages.currentIndex = index
        if (interactive && paging) selected(selectedUrl)
    }
    function sync() {
        if (!count) return
        const url = noteId && noteId === galleryNote && galleryUrl ? galleryUrl
                  : paging && rememberedUrl ? rememberedUrl : noteId === lastId ? selectedUrl : ""
        const index = url ? photos.indexOf(url) : -1
        lastId = noteId
        choose(index >= 0 ? index : 0, false)
    }
    // Tie deferred work to this delegate. Switching feeds can discard the
    // entire row before a pending photo list change reaches the next frame.
    Timer { id: pendingSync; interval: 0; onTriggered: album.sync() }
    Component.onCompleted: pendingSync.restart()
    onPhotosChanged: pendingSync.restart()
    onNoteIdChanged: pendingSync.restart()
    onRememberedUrlChanged: if (paging) pendingSync.restart()
    onGalleryUrlChanged: if (galleryUrl && galleryNote === noteId) pendingSync.restart()
    onGalleryNoteChanged: if (galleryNote && galleryNote === noteId) pendingSync.restart()
    onPagingChanged: pendingSync.restart()

    component Photo: Item {
        id: photo
        required property int index
        required property string modelData
        readonly property var info: album.mediaInfo?.[modelData]
        readonly property string position: qsTr("Photo %1 of %2").arg(album.startIndex + index + 1).arg(album.total)
        readonly property bool ready: picture.status === Image.Ready && picture.implicitWidth > 1
        readonly property bool unavailable: picture.status === Image.Error
            || (picture.status === Image.Ready && picture.implicitWidth <= 1)
        readonly property real naturalHeight: ready ? width * picture.implicitHeight / picture.implicitWidth
            : unavailable ? 56 : width / imageMedia.aspect(modelData, info?.ratio || 0)
        width: album.width
        height: album.paging ? pages.height : naturalHeight
        Accessible.role: Accessible.Button
        Accessible.name: info?.alt || position
        Accessible.description: info?.alt ? position : ""
        Accessible.ignored: album.paging && index !== album.currentIndex
        Accessible.onPressAction: view()
        function view() {
            album.choose(index)
            album.open(index)
        }
        Rectangle {
            id: outline
            anchors.fill: parent
            visible: !photo.ready
            color: theme.light ? "#f0f9ff" : "#172d3a"
            radius: 12
        }
        Item {
            id: surface
            anchors.fill: parent
            visible: photo.ready
            Image {
                id: picture
                anchors.fill: parent
                source: backend.imageSource(photo.modelData)
                sourceSize: Qt.size(1440, 1920)
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                visible: !animation.ready
            }
            GifOverlay {
                id: animation
                poster: picture
                playing: {
                    if (!album.foreground || !album.viewport?.visible || !album.delegateItem?.height
                        || (album.paging && photo.index !== pages.currentIndex)) return false
                    // A long stack can have several pictures on either side of the window.
                    const top = album.delegateItem.y + album.mapToItem(album.delegateItem, 0, 0).y
                        + photo.y - album.viewport.contentY
                    return top < album.viewport.height && top + photo.height > 0
                }
            }
            layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && visible && height < 2400
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: mask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }
        }
        Rectangle {
            id: mask
            anchors.fill: parent
            radius: 12
            visible: false
            layer.enabled: surface.layer.enabled
        }
        BusyIndicator {
            anchors.centerIn: parent
            width: 28
            height: width
            running: picture.status === Image.Loading
        }
        Text {
            anchors.centerIn: parent
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            font.pixelSize: 13
            color: theme.light ? "#2479a9" : "#79c4f2"
            visible: photo.unavailable
            textFormat: Text.PlainText
            text: photo.info?.alt || photo.modelData
        }
        TapHandler {
            onTapped: {
                if (photo.unavailable) Qt.openUrlExternally(photo.modelData)
                else photo.view()
            }
        }
    }

    Column {
        id: stack
        width: parent.width
        spacing: 8
        visible: !album.paging
        Repeater {
            model: album.paging ? [] : album.photos
            delegate: Photo {}
        }
    }

    ListView {
        id: pages
        property real targetHeight: album.width * 9 / 16
        readonly property var pageItem: currentItem
        readonly property real naturalHeight: pageItem ? pageItem.naturalHeight : album.width * 9 / 16
        function fit() {
            if (!moving && !dragging && currentItem) targetHeight = naturalHeight
        }
        width: album.width
        height: visible ? targetHeight : 0
        Behavior on height { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        visible: album.paging
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: 0
        preferredHighlightEnd: width
        highlightMoveDuration: 170
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.HorizontalFlick
        clip: true
        cacheBuffer: width
        model: album.paging ? album.photos : []
        delegate: Photo {}
        onNaturalHeightChanged: fit()
        onMovementEnded: {
            album.choose(currentIndex)
            fit()
        }
        onCurrentItemChanged: fit()
    }
    component Step: ToolButton {
        required property int direction
        readonly property string hint: direction > 0 ? qsTr("Next image") : qsTr("Previous image")
        anchors.verticalCenter: pages.verticalCenter
        width: 38
        height: width
        visible: album.paging && album.currentIndex + direction >= 0 && album.currentIndex + direction < album.count
        icon.source: direction > 0 ? "qrc:/icons/next.svg" : "qrc:/icons/previous.svg"
        icon.color: "white"
        icon.width: 18
        icon.height: 18
        hoverEnabled: true
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 450
        background: Rectangle { radius: width / 2; color: "#9810171c" }
        onClicked: album.choose(album.currentIndex + direction)
    }
    Step { direction: -1; anchors.left: parent.left; anchors.leftMargin: 12 }
    Step { direction: 1; anchors.right: parent.right; anchors.rightMargin: 12 }
    Row {
        id: dots
        anchors.top: pages.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        height: 20
        visible: album.paging
        readonly property int start: Math.max(0, Math.min(album.currentIndex - 3, album.count - 7))
        Repeater {
            model: album.paging ? Math.min(7, album.count) : 0
            delegate: Item {
                required property int index
                readonly property int page: dots.start + index
                readonly property bool active: page === album.currentIndex
                readonly property bool edge: (index === 0 && dots.start > 0) || (index === 6 && page < album.count - 1)
                width: 12
                height: dots.height
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.active ? 8 : parent.edge ? 4 : 6
                    height: width
                    radius: width / 2
                    color: theme.light ? "#46525a" : "#d0d6da"
                    opacity: parent.active ? 1 : 0.4
                }
                TapHandler { onTapped: album.choose(parent.page) }
            }
        }
    }
}
