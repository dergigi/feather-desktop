import QtQuick

// Take the secondary click before the enclosing post can open its menu.
// A recycled delegate must never act on a different note at release.
MouseArea {
    anchors.fill: parent
    property string targetId: ""
    property string pressedId: ""
    signal triggered()
    acceptedButtons: Qt.RightButton
    onPressed: pressedId = targetId
    onClicked: if (pressedId === targetId) triggered()
}
