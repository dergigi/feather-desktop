pragma ComponentBehavior: Bound
import QtQuick

// The provider crops and masks on its image thread, including on software Qt.
Item {
    id: picture
    required property string url
    anchors.fill: parent
    readonly property string origin: visible && backend.loggedIn && url ? backend.imageSource(url) : ""
    readonly property bool active: !!picture.Window.window?.active
    readonly property string weekly: origin && active ? origin + "/avatar/" + imageMedia.avatarWeek : ""

    RemoteImage {
        id: fresh
        anchors.fill: parent
        requestUrl: picture.weekly
        visible: status === Image.Ready && sourceSize.width > 1
        mipmap: true
    }
    Image {
        anchors.fill: parent
        source: picture.origin && !fresh.visible ? picture.origin + "/avatar/cached" : ""
        asynchronous: true
        cache: false
        mipmap: true
    }
}
