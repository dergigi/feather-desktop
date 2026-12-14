pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

Item {
    id: card
    required property var metadata
    required property var reference
    required property var controller
    required property bool selected
    required property color surround
    property string audioUrl: ""
    property string noteId: ""
    property string original: ""
    required property string youtubePoster
    readonly property bool youtube: !!youtubePoster
    signal copied()
    signal contextHandled()
    signal thread()
    signal gallery(string url)

    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color surface: theme.light ? "#f0f9ff" : "#172d3a"
    // Preview lookups normalize URLs and drop fragments. Copy the full
    // published link, including a timestamp or heading anchor.
    readonly property string published: /^https?:\/\//i.test(original)
        ? original.replace(/[.,)\]!?…]+$/, "") : ""
    readonly property string destination: secure(metadata.source) || secure(reference.url)
    readonly property string copyTarget: published || destination || audioUrl || identifier
    readonly property string host: destination.split("/")[2] || ""
    readonly property string imageUrl: secure(metadata.image)
    readonly property string type: (metadata.mediaType || "").toLowerCase()
    readonly property bool playlist: type === "application/x-mpegurl" || type === "application/vnd.apple.mpegurl"
    readonly property string identifier: reference.id || ""
    readonly property bool resolved: !!(metadata.title || metadata.description || imageUrl || metadata.site)
    implicitHeight: content.height

    function secure(url) {
        return typeof url === "string" && /^https:\/\/[^\s/@?#\\]+(?:[/?#]|$)/i.test(url) ? url : ""
    }
    function openSource() {
        // Preview cache keys omit fragments, including YouTube start times.
        if (youtube && published) Qt.openUrlExternally(published.replace(/^http:/i, "https:"))
        else if (destination) Qt.openUrlExternally(destination)
    }
    function copy(text) {
        if (!text) return
        backend.copySelection(text)
        copied()
    }
    Loader {
        id: content
        width: card.width
        sourceComponent: card.audioUrl ? episode
            : card.destination && (card.playlist || (card.type.startsWith("video/") && card.type !== "video/youtube")) ? video
            : card.destination && card.type.startsWith("image/") ? photo
            : card.destination && (card.youtube || card.resolved) ? web
            : card.identifier ? fallback : null
    }
    function showMenu(keyboard) {
        if (!copyTarget) return
        contextHandled()
        const menu = copyMenu.createObject(card, {link: copyTarget}) as Menu
        if (keyboard) menu.popup(card, 0, 0)
        else menu.popup()
    }
    Component {
        id: copyMenu
        Menu {
            id: destinationMenu
            required property string link
            onClosed: destinationMenu.destroy()
            MenuItem {
                text: qsTr("Copy link")
                icon.source: "qrc:/icons/copy.svg"
                onTriggered: card.copy(destinationMenu.link)
            }
        }
    }
    TapHandler {
        enabled: !!card.copyTarget
        acceptedButtons: Qt.RightButton
        onTapped: card.showMenu(false)
    }
    activeFocusOnTab: !!copyTarget && height > 0
    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy)) {
            copy(copyTarget)
            event.accepted = true
        } else if (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier) {
            showMenu(true)
            event.accepted = true
        }
    }
    Rectangle {
        anchors.fill: parent
        z: 1
        radius: 12
        color: "transparent"
        border.color: card.blue
        border.width: 2
        visible: card.activeFocus
    }

    component Artwork: RemoteImage {
        id: picture
        required property string url
        readonly property bool ready: status === Image.Ready && implicitWidth > 1
        readonly property bool failed: exhausted
        requestUrl: url ? backend.imageSource(url) : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(1200, 900)
        property color topColor: card.surround
        property color bottomColor: topColor
        MediaCorners {
            visible: picture.ready
            surround: picture.topColor
            lowerSurround: picture.bottomColor
        }
    }

    component External: ToolButton {
        visible: !!card.destination
        implicitWidth: 48
        implicitHeight: 48
        focusPolicy: Qt.NoFocus
        Accessible.name: qsTr("Open podcast source")
        ToolTip.visible: hovered
        ToolTip.delay: 350
        ToolTip.text: card.host
        contentItem: Text {
            text: "↗"
            color: card.blue
            font.pixelSize: 20
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        onClicked: card.openSource()
    }

    component Caption: Text {
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: card.muted
        font.pixelSize: 12
    }

    Component {
        id: episode
        Rectangle {
            radius: 16
            color: card.surface
            implicitHeight: playerRow.y + playerRow.height + 12
            RowLayout {
                id: titleRow
                x: 12
                y: 4
                width: parent.width - 18
                spacing: 4
                ItemDelegate {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: Math.max(48, episodeTitle.implicitHeight + 8)
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    Accessible.name: episodeTitle.text
                    contentItem: Caption {
                        id: episodeTitle
                        text: card.metadata.title || card.metadata.site || card.host || qsTr("Podcast episode")
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        font.pixelSize: 15
                        font.weight: Font.Medium
                        color: card.ink
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: card.thread()
                }
                External {}
            }
            Item {
                id: playerRow
                x: 12
                y: titleRow.y + titleRow.height + 2
                width: parent.width - 24
                height: controls.height
                Artwork {
                    id: cover
                    topColor: card.surface
                    visible: !!url && !failed && playerRow.width >= 276
                    width: visible ? Math.min(72, playerRow.width / 4) : 0
                    height: controls.height
                    sourceSize: Qt.size(256, 256)
                    url: card.imageUrl
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Podcast artwork")
                    Accessible.onPressAction: card.gallery(url)
                    TapHandler { onTapped: card.gallery(cover.url) }
                }
                Clip {
                    id: controls
                    x: cover.width ? cover.width + 8 : 0
                    width: playerRow.width - x
                    sourceUrl: card.audioUrl
                    noteId: card.noteId
                    title: card.metadata.title || qsTr("Podcast episode")
                    artist: card.metadata.site || card.host
                    byline: artist === title ? "" : artist
                    durationMs: card.metadata.duration || 0
                    controller: card.controller
                    selected: card.selected
                    audioOnly: true
                    poster: card.imageUrl ? backend.imageSource(card.imageUrl) : ""
                }
            }
        }
    }

    Component {
        id: fallback
        Rectangle {
            radius: 12
            color: card.surface
            implicitHeight: Math.max(64, detail.implicitHeight + 16)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 6
                spacing: 6
                ControlsImpl.IconImage {
                    source: "qrc:/icons/podcast.svg"
                    color: card.blue
                    sourceSize: Qt.size(24, 24)
                }
                ColumnLayout {
                    id: detail
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.leftMargin: 6
                    spacing: 3
                    Caption {
                        Layout.fillWidth: true
                        text: card.reference.episode ? qsTr("Podcast episode") : qsTr("Podcast")
                        color: card.ink
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Caption {
                        Layout.fillWidth: true
                        text: card.identifier.replace(/^podcast:(item:)?guid:/, "")
                    }
                    TapHandler { onTapped: card.thread() }
                }
                External {}
                ToolButton {
                    implicitWidth: 48
                    implicitHeight: 48
                    icon.source: "qrc:/icons/copy.svg"
                    icon.color: card.blue
                    focusPolicy: Qt.NoFocus
                    Accessible.name: qsTr("Copy podcast identifier")
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name
                    onClicked: card.copy(card.identifier)
                }
            }
        }
    }

    Component {
        id: web
        Rectangle {
            color: card.surface
            radius: 12
            implicitHeight: summary.y + summary.height + 14
            Accessible.role: Accessible.Link
            Accessible.name: [card.metadata.title, card.host].filter(Boolean).join(" · ")
            Accessible.onPressAction: card.openSource()
            Accessible.description: qsTr("Ctrl+C copies this link")
            Artwork {
                id: banner
                bottomColor: card.surface
                width: parent.width
                height: card.youtube ? width * 9 / 16 : url && !failed ? width / 1.91 : 0
                url: card.youtubePoster || card.imageUrl
                Rectangle {
                    visible: card.youtube
                    anchors.centerIn: parent
                    width: 48
                    height: 48
                    radius: 24
                    color: Qt.alpha(card.surround, 0.9)
                    ControlsImpl.IconImage {
                        anchors.centerIn: parent
                        source: "qrc:/icons/play.svg"
                        sourceSize: Qt.size(28, 28)
                        color: card.blue
                    }
                }
            }
            Column {
                id: summary
                x: 14
                y: banner.height + 14
                width: parent.width - 28
                spacing: card.youtube ? 4 : 6
                Caption {
                    visible: !!text
                    width: parent.width
                    text: card.youtube && card.metadata.title === "YouTube" ? "" : card.metadata.title || ""
                    color: card.ink
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    font.pixelSize: 15
                    font.weight: Font.Medium
                }
                Caption {
                    visible: !!text
                    width: parent.width
                    text: card.youtube ? "" : card.metadata.description || ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    font.pixelSize: 13
                }
                Caption {
                    width: parent.width
                    color: card.youtube ? card.muted : card.blue
                    text: {
                        if (card.youtube) return card.metadata.description ? card.metadata.description + " · YouTube" : "YouTube"
                        const site = card.metadata.site || ""
                        return site && site.toLowerCase() !== card.host.toLowerCase()
                            ? card.host + " · " + site : card.host
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                property point start
                property bool cancelled: false
                onPressed: mouse => {
                    start = Qt.point(mouse.x, mouse.y)
                    cancelled = false
                }
                onPositionChanged: mouse => {
                    if (Math.hypot(mouse.x - start.x, mouse.y - start.y) > Application.styleHints.startDragDistance)
                        cancelled = true
                }
                onCanceled: cancelled = true
                onClicked: if (!cancelled) card.openSource()
            }
        }
    }

    Component {
        id: video
        Item {
            implicitHeight: width / movie.ratio
            Clip {
                id: movie
                surround: card.surround
                width: parent.width
                hls: card.playlist
                sourceUrl: card.destination
                noteId: card.noteId
                controller: card.controller
                selected: card.selected
                audioOnly: false
                poster: card.imageUrl ? backend.imageSource(card.imageUrl) : ""
            }
        }
    }
    Component {
        id: photo
        Item {
            readonly property real ratio: image.ready ? image.implicitWidth / image.implicitHeight
                : imageMedia.aspect(card.destination)
            implicitHeight: image.failed ? 48 : Math.min(width * 2, width / ratio)
            Artwork {
                id: image
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                url: card.destination
                sourceSize: Qt.size(1440, 1920)
            }
            Caption {
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: image.failed
                text: card.host
                color: card.blue
            }
            Accessible.role: Accessible.Button
            Accessible.name: card.metadata.title || card.host
            Accessible.onPressAction: card.gallery(card.destination)
            TapHandler {
                onTapped: card.gallery(card.destination)
            }
        }
    }
}
