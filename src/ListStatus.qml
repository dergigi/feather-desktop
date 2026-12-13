pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: bar
    required property ListEdits edits
    visible: !!edits.status
    spacing: 6
    Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        text: bar.edits.status
        textFormat: Text.PlainText
        maximumLineCount: 3
        wrapMode: Text.Wrap
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        color: theme.light ? "#2479a9" : "#79c4f2"
        ToolTip.text: text
        ToolTip.visible: hover.hovered && truncated
        HoverHandler { id: hover }
    }
    Button {
        visible: !!bar.edits.undo
        text: qsTr("Undo")
        flat: true
        onClicked: bar.edits.reverse()
    }
}
