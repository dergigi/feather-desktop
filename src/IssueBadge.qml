pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

RowLayout {
    id: badge
    required property var issue
    required property int stateCode
    signal browse(string address)
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property string label: stateCode === 1631 ? qsTr("Resolved") : stateCode === 1632
        ? qsTr("Closed") : stateCode === 1633 ? qsTr("Draft") : qsTr("Open")
    readonly property string glyph: stateCode === 1631 ? "issue-resolved" : stateCode === 1632
        ? "issue-closed" : stateCode === 1633 ? "issue-draft" : issue.feature ? "feature-request" : "bug-report"
    spacing: 8

    ControlsImpl.IconImage {
        source: "qrc:/icons/" + badge.glyph + ".svg"
        sourceSize: Qt.size(20, 20)
        color: badge.stateCode === 1630 ? badge.blue : badge.muted
        Accessible.role: Accessible.Graphic
        Accessible.name: badge.label
        HoverHandler { id: hover }
        ToolTip.visible: hover.hovered
        ToolTip.text: badge.label
    }
    AbstractButton {
        id: repository
        visible: !!badge.issue.repository
        Layout.maximumWidth: Math.max(0, badge.width - 30)
        implicitHeight: 26
        implicitWidth: caption.implicitWidth
        focusPolicy: Qt.NoFocus
        Accessible.name: qsTr("Open issues for %1").arg(badge.issue.name || "")
        onClicked: badge.browse(badge.issue.repository)
        contentItem: Label {
            id: caption
            font.pixelSize: 13
            font.weight: Font.Medium
            font.underline: repository.hovered
            textFormat: Text.PlainText
            color: badge.blue
            text: badge.issue.name || ""
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
    Item { Layout.fillWidth: true }
}
