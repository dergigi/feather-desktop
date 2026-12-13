pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Label {
    id: bar
    required property ListEdits edits
    visible: !!edits.status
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
