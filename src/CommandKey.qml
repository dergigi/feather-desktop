import QtQuick
import "Commands.js" as Commands

Shortcut {
    id: key
    // Use a distinct name when one binding has several meanings.
    property string command: sequence || sequences[0] || ""
    property bool applicable: true
    Component.onCompleted: Commands.shortcuts.add(key)
    Component.onDestruction: Commands.shortcuts.delete(key)
}
