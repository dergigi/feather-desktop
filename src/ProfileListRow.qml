pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

ItemDelegate {
    id: row
    required property var person
    required property IdentityDetails identityDetails
    required property bool exposed
    required property bool current
    property bool mutedAccount: false
    readonly property string author: person.author || person.key || ""
    readonly property string name: person.name || person.label || ""
    readonly property string detail: badge.label || (person.handle ? "@" + person.handle
        : person.label && person.label !== name ? person.label : "")
    readonly property bool following: !!backend.profile.following?.includes(author)
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    height: Math.max(64, title.implicitHeight + 24)
    horizontalPadding: 24
    verticalPadding: 12
    focusPolicy: Qt.NoFocus
    Accessible.name: [name, detail, mutedAccount ? qsTr("Muted") : "",
        following ? qsTr("Following") : qsTr("Not following")].filter(Boolean).join(", ")
    Accessible.selected: current
    CommandKey {
        sequence: "Alt+I"
        enabled: row.current && row.exposed && badge.visible && !row.identityDetails.visible
        onActivated: badge.click()
    }
    background: Rectangle {
        color: row.blue
        opacity: row.highlighted ? 0.16 : row.hovered ? 0.08 : 0
    }
    contentItem: RowLayout {
        spacing: 12
        Avatar {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            person: ({name: row.name, avatar: row.person.avatar || ""})
        }
        ColumnLayout {
            id: title
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: row.name
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.weight: Font.Medium
                color: theme.light ? "#293945" : "#e5edf2"
            }
            Text {
                Layout.fillWidth: true
                visible: !!text
                text: row.detail
                textFormat: Text.PlainText
                color: row.muted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
        ControlsImpl.IconImage {
            visible: row.mutedAccount
            source: "qrc:/icons/muted-person.svg"
            color: theme.light ? "#a83838" : "#f1a4a4"
            sourceSize: Qt.size(20, 20)
        }
        Item {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            IdentityBadge {
                id: badge
                anchors.fill: parent
                compact: true
                details: row.identityDetails
                claim: row.person.nip05 || ""
                author: row.author
                exposed: row.exposed
            }
        }
        ControlsImpl.IconImage {
            source: row.following ? "qrc:/icons/person-check.svg" : "qrc:/icons/person.svg"
            color: row.following ? row.blue : row.muted
            sourceSize: Qt.size(22, 22)
        }
    }
}
