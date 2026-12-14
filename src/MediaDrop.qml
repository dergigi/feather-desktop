pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

DropArea {
    id: zone
    required property color blue
    required property color panel
    required property bool allowUpload
    required property bool acceptPixels
    property bool mediaDrag: false
    property bool attachOnly: false
    readonly property bool offerUpload: mediaDrag && allowUpload && backend.uploadOnPick
    readonly property bool automatic: offerUpload && !attachOnly
    function privateDrop(event) {
        return incomingMedia.shiftDrop() || (localTarget.visible
            && localTarget.contains(localTarget.mapFromItem(zone, event.x, event.y)))
    }
    signal uploadRequested(var files)
    signal imageDropped(var image, bool upload)
    function pixelFormat(event) {
        if (!acceptPixels) return ""
        // Browsers can include the source page alongside the image. Use only
        // the offered bytes. Local file lists and Nostr links keep their routes.
        if (event.hasUrls && (event.urls.length !== 1 || !/^https?:\/\//i.test(String(event.urls[0])))) return ""
        return incomingMedia.imageMime(event.formats)
    }

    onEntered: event => {
        mediaDrag = !!pixelFormat(event) || (event.hasUrls && event.urls.every(url => String(url).startsWith("file:")))
        event.accepted = mediaDrag || event.hasUrls
        attachOnly = privateDrop(event)
    }
    onPositionChanged: event => attachOnly = privateDrop(event)
    onDropped: event => {
        const format = pixelFormat(event)
        const upload = automatic && !privateDrop(event)
        if (format) {
            imageDropped({format, bytes: event.getDataAsArrayBuffer(format)}, upload)
        } else if (upload && event.hasUrls && event.urls.every(url => String(url).startsWith("file:"))) {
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
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: zone.blue
            text: zone.automatic ? qsTr("Upload publicly") : zone.mediaDrag ? qsTr("Attach only")
                : qsTr("Drop a Nostr link, pictures or videos here")
        }
        Rectangle {
            id: localTarget
            visible: zone.offerUpload && zone.height > 150
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            height: 42
            width: label.implicitWidth + 36
            radius: height / 2
            color: zone.attachOnly ? zone.blue : "transparent"
            border.color: zone.blue
            Label {
                id: label
                anchors.centerIn: parent
                text: qsTr("Attach only")
                color: zone.attachOnly ? zone.panel : zone.blue
            }
        }
    }
}
