pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: card
    required property var metadata
    required property var reference
    required property var controller
    required property bool selected
    property string audioUrl: ""
    property string noteId: ""
    property string original: ""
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
    readonly property string identifier: reference.id || ""
    readonly property bool resolved: !!(metadata.title || metadata.description || imageUrl || metadata.site)
    implicitHeight: content.height

    function secure(url) {
        return typeof url === "string" && /^https:\/\/[^\s/@?#\\]+(?:[/?#]|$)/i.test(url) ? url : ""
    }
    function openSource() {
        if (destination) Qt.openUrlExternally(destination)
    }
    function copy(text) {
        if (!text) return
        backend.copySelection(text)
        copied()
    }
    function duration(ms) {
        const s = Math.floor(ms / 1000)
        if (!(ms > 0)) return ""
        const mins = Math.floor(s / 60)
        const hours = Math.floor(mins / 60)
        const pad = n => String(n).padStart(2, "0")
        return (hours ? hours + ":" + pad(mins % 60) : String(mins)) + ":" + pad(s % 60)
    }

    Loader {
        id: content
        width: card.width
        sourceComponent: card.audioUrl ? episode
            : card.destination && card.type.startsWith("video/") && card.type !== "video/youtube" ? video
            : card.destination && card.type.startsWith("image/") ? photo
            : card.destination && card.resolved ? web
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

    component Artwork: Image {
        id: picture
        required property string url
        readonly property bool ready: status === Image.Ready && implicitWidth > 1
        readonly property bool failed: status === Image.Error || (status === Image.Ready && !ready)
        source: url ? backend.imageSource(url) : ""
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(1200, 900)
        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && ready
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: corners
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
        Rectangle {
            id: corners
            anchors.fill: parent
            visible: false
            radius: 12
            layer.enabled: picture.layer.enabled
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
        property bool held: false
        onPressed: held = false
        onPressAndHold: { held = true; card.copy(card.copyTarget) }
        onClicked: if (!held) card.openSource()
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
                    Layout.preferredHeight: Math.max(48, title.implicitHeight + 8)
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    Accessible.name: title.text
                    contentItem: Caption {
                        id: title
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
                Column {
                    id: controls
                    x: cover.width ? cover.width + 8 : 0
                    width: playerRow.width - x
                    spacing: 6
                    Clip {
                        id: player
                        width: parent.width
                        sourceUrl: card.audioUrl
                        noteId: card.noteId
                        title: card.metadata.title || qsTr("Podcast episode")
                        artist: card.metadata.site || card.host
                        controller: card.controller
                        selected: card.selected
                        audioOnly: true
                        poster: ""
                    }
                    RowLayout {
                        width: parent.width
                        spacing: 8
                        Caption {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: card.metadata.site || card.host
                        }
                        Caption {
                            readonly property string total: card.duration(player.transport.player?.duration || card.metadata.duration)
                            text: player.transport.position ? card.duration(player.transport.position) + (total ? " / " + total : "") : total
                        }
                        TapHandler { onTapped: card.thread() }
                    }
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
                width: parent.width
                height: url && !failed ? width / 1.91 : 0
                url: card.imageUrl
            }
            Column {
                id: summary
                x: 14
                y: banner.height + 14
                width: parent.width - 28
                spacing: 6
                Caption {
                    visible: !!text
                    width: parent.width
                    text: card.metadata.title || ""
                    color: card.ink
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    font.pixelSize: 15
                    font.weight: Font.Medium
                }
                Caption {
                    visible: !!text
                    width: parent.width
                    text: card.metadata.description || ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    font.pixelSize: 13
                }
                Caption {
                    width: parent.width
                    color: card.blue
                    text: {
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
                onPressAndHold: {
                    if (cancelled) return
                    cancelled = true
                    card.copy(card.copyTarget)
                }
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
                width: parent.width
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
            implicitHeight: image.failed ? 48 : image.ready
                ? Math.min(width * 2, width * image.implicitHeight / image.implicitWidth) : width * 9 / 16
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
            Accessible.onPressAction: image.failed ? card.openSource() : card.gallery(card.destination)
            TapHandler {
                property bool held: false
                onPressedChanged: if (pressed) held = false
                onLongPressed: { held = true; card.copy(card.copyTarget) }
                onTapped: if (!held) image.failed ? card.openSource() : card.gallery(card.destination)
            }
        }
    }
}
