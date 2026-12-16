pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Menu {
    id: actions
    required property bool available
    required property string source
    property string link: source
    required property var pictures
    required property color surface
    property bool hasDescription: false
    property bool showingDescription: false
    readonly property bool busy: visible || confirm.visible
    readonly property bool ready: available && !busy && !!source
    readonly property bool external: link.startsWith("https://") || (link.startsWith("blossom:") && !backend.exporting)
    function openBrowser() {
        if (link.startsWith("blossom:")) backend.resolvePhoto(link)
        else if (link.startsWith("https://")) Qt.openUrlExternally(link)
    }
    signal toggleDescription()
    signal copied()
    signal openFile(bool asShare)
    signal reveal()
    width: 232
    background: Rectangle { radius: 16; color: actions.surface }
    y: parent.height
    x: parent.width - width

    function copyLink() { streamCache.copy(link); copied() }
    function saveAll() {
        if (backend.exporting || pictures.length < 2) return
        confirm.urls = pictures.slice()
        confirm.open()
    }
    function dismiss() {
        close()
        confirm.close()
    }

    component Key: CommandKey { command: "gallery:" + (sequence || sequences[0]); enabled: actions.ready; autoRepeat: false }
    Key { sequence: "Y"; onActivated: actions.copyLink() }
    Key { sequence: "Alt+M"; onActivated: { actions.reveal(); actions.open() } }
    Key { sequence: "O"; enabled: actions.ready && actions.external; onActivated: actions.openBrowser() }
    Key { sequence: "Alt+O"; enabled: Qt.platform.os === "linux" && actions.ready && !backend.exporting; onActivated: actions.openFile(false) }
    Key { sequence: "Ctrl+Shift+S"; enabled: Qt.platform.os === "linux" && actions.ready && !backend.exporting; onActivated: actions.openFile(true) }
    Key { sequence: "Ctrl+C"; enabled: actions.ready && !backend.exporting; onActivated: backend.copyPhoto(actions.source) }
    Key { sequence: "S"; enabled: actions.ready && !backend.exporting; onActivated: backend.savePhoto(actions.source) }
    Key { sequence: "Shift+S"; onActivated: backend.albumTotal ? backend.stopAlbumSave() : actions.saveAll() }

    MenuItem {
        text: actions.showingDescription ? qsTr("Hide description") : qsTr("Show description")
        visible: actions.hasDescription
        height: visible ? implicitHeight : 0
        enabled: visible
        icon.source: "qrc:/icons/info.svg"
        onTriggered: actions.toggleDescription()
    }
    MenuItem {
        text: qsTr("Save all images")
        enabled: actions.pictures.length > 1 && !backend.exporting
        icon.source: "qrc:/icons/save.svg"
        onTriggered: actions.saveAll()
    }
    MenuItem {
        visible: Qt.platform.os === "linux"
        enabled: visible && !backend.exporting
        text: qsTr("Open in another app")
        icon.source: "qrc:/icons/external.svg"
        onTriggered: actions.openFile(false)
    }
    MenuItem {
        text: qsTr("Copy image link")
        icon.source: "qrc:/icons/link.svg"
        onTriggered: actions.copyLink()
    }
    MenuItem {
        text: qsTr("Open in browser")
        icon.source: "qrc:/icons/external.svg"
        enabled: actions.external
        onTriggered: actions.openBrowser()
    }
    Dialog {
        id: confirm
        parent: Overlay.overlay
        implicitHeight: visible ? implicitHeaderHeight + topPadding + implicitContentHeight
            + bottomPadding + implicitFooterHeight + 2 * spacing : 0
        property var urls: []
        anchors.centerIn: parent
        width: Math.min(380, parent ? parent.width - 32 : 380)
        modal: true
        focus: true
        background: Rectangle { radius: 24; color: theme.light ? "#ffffff" : "#10171c" }
        title: qsTr("Save all images?")
        onOpened: standardButton(Dialog.Save).forceActiveFocus()
        Shortcut {
            sequences: ["Return", "Enter"]
            enabled: confirm.visible && confirm.standardButton(Dialog.Save).activeFocus
            onActivated: confirm.accept()
        }
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: Label {
            text: qsTr("Save %1 images to Pictures/Feather? Feather will download any missing images.").arg(confirm.urls.length)
            wrapMode: Text.Wrap
        }
        onAccepted: if (actions.available && !backend.exporting) backend.savePhotos(urls)
        onClosed: urls = []
    }
}
