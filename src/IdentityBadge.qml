pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

AbstractButton {
    id: badge
    required property string claim
    required property string author
    required property bool exposed
    required property IdentityDetails details
    property bool compact: false
    readonly property string label: lookup.info.label || claim
    readonly property string status: lookup.info.status || "pending"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    visible: !!claim && !!author
    implicitWidth: compact ? 32 : line.implicitWidth
    implicitHeight: compact ? 32 : 24
    focusPolicy: Qt.NoFocus
    Accessible.name: qsTr("NIP-05 verification details")
    Accessible.description: label + " · " + (lookup.info.detail || "")
    ToolTip.visible: hovered
    ToolTip.delay: 450
    ToolTip.text: lookup.info.detail || ""
    onClicked: details.show(claim, author)
    IdentityWatch {
        id: lookup
        claim: badge.claim
        author: badge.author
        exposed: badge.visible && badge.exposed && !badge.details.visible
    }
    contentItem: RowLayout {
        id: line
        spacing: 6
        Text {
            visible: !badge.compact
            Layout.maximumWidth: Math.max(0, badge.availableWidth - 26)
            Layout.minimumWidth: 0
            text: badge.label
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            color: badge.muted
            font.underline: badge.hovered
        }
        Item {
            Layout.alignment: Qt.AlignVCenter | Qt.AlignHCenter
            implicitWidth: 18
            implicitHeight: 18
            BusyIndicator {
                anchors.centerIn: parent
                width: 16
                height: 16
                visible: badge.status === "pending"
                running: visible && lookup.active
            }
            ControlsImpl.IconImage {
                anchors.centerIn: parent
                visible: badge.status !== "pending"
                sourceSize: Qt.size(18, 18)
                source: badge.status === "valid" ? lookup.info.root ? "qrc:/icons/double-check.svg" : "qrc:/icons/check.svg"
                    : badge.status === "invalid" ? "qrc:/icons/warning.svg" : "qrc:/icons/info.svg"
                color: badge.status === "valid" ? "#36a866"
                    : badge.status === "invalid" ? (theme.light ? "#a83838" : "#f1a4a4") : badge.muted
            }
        }
        Item { visible: !badge.compact; Layout.fillWidth: true }
    }
}
