pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: review
    required property var plan
    required property string comment
    contentWidth: availableWidth
    implicitHeight: Math.min(column.implicitHeight, 200)
    clip: true
    ColumnLayout {
        id: column
        width: review.availableWidth - 12
        spacing: 8
        Label {
            visible: !!review.plan.completed
            text: qsTr("%1 already paid. Remaining shares").arg(review.plan.completed || 0)
        }
        Repeater {
            model: review.plan.recipients || []
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 2
                Label {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                    text: qsTr("%1 sats").arg(parent.modelData.sats) + "  ·  " + parent.modelData.destination
                    font.weight: Font.Medium
                }
                Label {
                    Layout.fillWidth: true
                    text: parent.modelData.pubkey
                    wrapMode: Text.WrapAnywhere
                    font.pixelSize: 12
                    opacity: 0.65
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: !!review.comment
            text: qsTr("Public message") + "\n" + review.comment
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
    }
}
