pragma ComponentBehavior: Bound
import QtQuick
import QtNetwork

// The provider returns a transparent pixel on a miss. Give the reader the
// same two retries as Android without changing the account's disk cache key.
Image {
    id: picture
    required property string requestUrl
    property bool retryEnabled: !!parent?.visible
    readonly property bool retryActive: retryEnabled && Window.active && backend.loggedIn
        && NetworkInformation.reachability !== NetworkInformation.Reachability.Disconnected
    readonly property bool loadFailed: status === Image.Error || (status === Image.Ready && implicitWidth <= 1)
    readonly property bool exhausted: loadFailed && retryCount >= 2
    property int retryCount: 0
    property string revision: ""
    asynchronous: true
    source: requestUrl ? requestUrl + revision : ""
    onRequestUrlChanged: {
        retryCount = 0
        revision = ""
    }
    onRetryActiveChanged: if (retryActive && loadFailed) retryCount = 0

    Timer {
        interval: picture.retryCount ? 4000 : 1000
        running: picture.retryActive && !!picture.requestUrl && picture.loadFailed && !picture.exhausted
        onTriggered: {
            // Let simultaneous copies of the same image share a Qt request.
            picture.revision = "/retry/" + Math.floor(Date.now() / 1000)
            ++picture.retryCount
        }
    }
}
