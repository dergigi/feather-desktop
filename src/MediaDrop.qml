pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

DropArea {
    id: zone
    required property color blue
    required property color panel
    required property bool allowUpload
    property bool localDrag: false
    readonly property bool offerUpload: localDrag && allowUpload && backend.uploadOnPick && height >= 148
    signal uploadRequested(var files)

    // The target appears during a drag. A drop where it just appeared
    // stays private until the pointer has actually moved onto the target.
    property bool outside: false
    onOfferUploadChanged: { outside = false; highlighted = false }
    property bool highlighted: false
    function overUpload(event) {
        return zone.offerUpload && upload.contains(upload.mapFromItem(zone, event.x, event.y))
    }
    onEntered: event => {
        event.accepted = event.hasUrls
        localDrag = event.hasUrls && event.urls.every(url => String(url).startsWith("file:"))
        highlighted = false
        outside = !overUpload(event)
    }
    onPositionChanged: event => {
        const over = overUpload(event)
        if (!over) outside = true
        highlighted = outside && over
    }
    onDropped: event => {
        if (highlighted && overUpload(event) && event.urls.every(url => String(url).startsWith("file:"))) {
            const files = attachmentPicker.files(incomingMedia.localFiles(event.urls))
            if (files.length) uploadRequested(files)
        } else incomingMedia.receive(event.urls)
        event.accept(Qt.CopyAction)
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 6
        visible: zone.containsDrag
        color: Qt.alpha(zone.panel, 0.96)
        border.color: zone.blue
        border.width: 2
        radius: 12
        Label {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: upload.visible ? -30 : 0
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: zone.blue
            text: qsTr("Drop a Nostr link, pictures or videos here")
        }
        Rectangle {
            id: upload
            visible: zone.offerUpload
            anchors.centerIn: parent
            anchors.verticalCenterOffset: 26
            width: Math.min(parent.width - 24, title.implicitWidth + 40)
            height: 48
            radius: height / 2
            color: zone.highlighted ? zone.blue : "transparent"
            border.color: zone.blue
            Label {
                id: title
                anchors.centerIn: parent
                text: qsTr("Upload publicly")
                color: zone.highlighted ? zone.panel : zone.blue
            }
        }
    }
}
