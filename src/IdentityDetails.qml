pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: sheet
    property string claim: ""
    property string author: ""
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    signal copied()
    function show(raw, key) {
        claim = raw
        author = key
        open()
    }
    onClosed: {
        claim = ""
        author = ""
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(484, parent.width - 30)
    height: Math.min(body.implicitHeight + padding * 2, parent.height - 32)
    modal: true
    focus: true
    padding: 22
    Material.accent: blue
    Overlay.modal: Rectangle { color: "#85000000" }
    background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
    IdentityWatch {
        id: lookup
        claim: sheet.claim
        author: sheet.author
        exposed: sheet.visible
    }
    contentItem: ColumnLayout {
        id: body
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: "NIP-05"
                font.pixelSize: 18
                font.weight: Font.DemiBold
                color: sheet.ink
            }
            BusyIndicator {
                implicitWidth: 24
                implicitHeight: 24
                visible: lookup.info.status === "pending"
                running: visible && lookup.active
            }
            ToolButton {
                icon.source: "qrc:/icons/copy.svg"
                icon.color: sheet.blue
                Accessible.name: qsTr("Copy verification details")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                onClicked: {
                    backend.copySelection(record.text)
                    sheet.copied()
                }
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.min(400, record.implicitHeight)
            contentWidth: availableWidth
            clip: true
            TextArea {
                id: record
                padding: 0
                text: [sheet.claim, lookup.info.detail, lookup.info.endpoint, sheet.author].filter(Boolean).join("\n\n")
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: sheet.ink
                background: null
            }
        }
        Button {
            Layout.alignment: Qt.AlignRight
            text: qsTr("Close")
            onClicked: sheet.close()
        }
    }
}
