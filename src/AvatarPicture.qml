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
    property int attempt: 0
    onWeeklyChanged: attempt = 0

    Image {
        id: fresh
        anchors.fill: parent
        source: picture.weekly ? picture.weekly + "/" + picture.attempt : ""
        asynchronous: true
        // The provider returns a transparent pixel on a failed lookup.
        visible: status === Image.Ready && sourceSize.width > 1
        mipmap: true
    }
    Timer {
        interval: picture.attempt ? 4000 : 1000
        running: !!picture.weekly && picture.attempt < 2 && !fresh.visible
            && (fresh.status === Image.Ready || fresh.status === Image.Error)
        onTriggered: ++picture.attempt
    }
    Image {
        anchors.fill: parent
        source: picture.origin && !fresh.visible ? picture.origin + "/avatar/cached" : ""
        asynchronous: true
        cache: false
        mipmap: true
    }
}
