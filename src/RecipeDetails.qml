pragma ComponentBehavior: Bound
import QtQuick

Column {
    id: details
    required property var note
    required property real unit
    required property bool reader
    readonly property var labels: {
        const prep = (note.prep || "").trim().slice(0, 80)
        const cook = (note.cook || "").trim().slice(0, 80)
        const servings = (note.servings || "").trim().slice(0, 80)
        const lines = []
        if (prep) lines.push(qsTr("Prep: %1").arg(prep))
        if (cook) lines.push(qsTr("Cook: %1").arg(cook))
        if (servings) lines.push(qsTr("Servings: %1").arg(servings))
        return lines
    }
    readonly property bool hasDetails: labels.length > 0
    leftPadding: reader ? 24 : 0
    rightPadding: leftPadding
    spacing: 2

    Repeater {
        model: details.labels
        delegate: Text {
            required property string modelData
            width: Math.max(0, details.width - details.leftPadding - details.rightPadding)
            text: modelData
            textFormat: Text.PlainText
            font.pixelSize: Math.max(12, details.unit * 0.75)
            font.weight: Font.Medium
            color: theme.light ? "#647582" : "#a8bac6"
            wrapMode: Text.Wrap
            lineHeight: 1.25
        }
    }
}
