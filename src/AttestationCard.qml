pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Layouts

Rectangle {
    id: card
    required property var note
    property bool compact: false
    property real unit: 16
    property var controller: ({available: false, viewport: null})
    readonly property var claim: note.attestation || ({})
    readonly property var assertion: claim.preview
    readonly property string selection: explanation.selection
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    signal activated()
    signal navigate(string key)
    signal profile(string key)
    signal link(string url)
    signal textSelected(var entry, var editor)
    signal contextHandled()
    signal contextRequested(var entry, var editor, string link)
    signal copied()

    implicitHeight: content.implicitHeight + 24
    radius: 16
    color: theme.light ? "#f5fafd" : "#18232b"

    function dateLabel(seconds) {
        const date = new Date(seconds * 1000)
        return date.toLocaleDateString(Qt.locale(), "d MMM yyyy") + " " + date.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }

    component Status: Column {
        id: summary
        required property var dataMap
        readonly property string status: dataMap.status || ""
        readonly property string label: status === "valid" ? qsTr("Valid")
            : status === "invalid" ? qsTr("Invalid")
            : status === "revoked" ? qsTr("Revoked")
            : status === "verifying" ? qsTr("Verifying") : qsTr("Unknown status")
        spacing: 8
        RowLayout {
            width: parent.width
            spacing: 8
            ControlsImpl.IconImage {
                source: "qrc:/icons/" + (summary.status === "valid" ? "issue-resolved"
                    : ["invalid", "revoked"].includes(summary.status) ? "close" : "info") + ".svg"
                sourceSize: Qt.size(22, 22)
                color: card.blue
            }
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: qsTr("Attestation · %1").arg(summary.label)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: card.blue
                font.pixelSize: card.unit * 0.9
                font.weight: Font.DemiBold
                Accessible.description: qsTr("Status stated by the issuer")
                ToolTip.text: Accessible.description
                ToolTip.visible: statusHover.hovered
                HoverHandler { id: statusHover }
            }
        }
        Repeater {
            model: ["from", "until"]
            delegate: Label {
                required property string modelData
                readonly property var seconds: summary.dataMap[modelData]
                visible: typeof seconds === "number" && seconds >= 0 && seconds <= 253402300799
                width: summary.width
                text: !visible ? "" : (modelData === "from" ? qsTr("Valid from %1") : qsTr("Valid until %1"))
                    .arg(card.dateLabel(seconds))
                textFormat: Text.PlainText
                color: card.muted
                font.pixelSize: card.unit * 0.82
                wrapMode: Text.Wrap
            }
        }
    }

    component SubjectLink: AbstractButton {
        id: subject
        required property string key
        visible: !!key
        readonly property bool external: key.includes(":") && !backend.addressLink(key) && !!backend.addressLink(key, true)
        implicitHeight: caption.implicitHeight + 16
        Accessible.name: caption.text
        onClicked: card.navigate(key)
        contentItem: Label {
            id: caption
            text: subject.external ? qsTr("Open attested note in browser") : qsTr("View attested note")
            color: card.blue
            font.pixelSize: card.unit * 0.9
            font.weight: Font.Medium
            font.underline: subject.hovered || subject.visualFocus
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }

    component Explanation: Item {
        id: prose
        required property var entry
        required property bool condensed
        readonly property string selection: body.selectedText
        signal open()
        width: parent.width
        implicitHeight: condensed ? Math.min(body.implicitHeight, Math.ceil(metrics.height * 1.35 * 8)) : body.implicitHeight
        visible: implicitHeight > 0
        clip: implicitHeight < body.implicitHeight
        FontMetrics { id: metrics; font.pixelSize: card.unit }
        LinkBody {
            id: body
            width: prose.width
            previewLines: prose.condensed ? 8 : 0
            interactiveFold: false
            unit: card.unit
            previews: false
            // Keep link text, including standalone URLs, without starting a
            // media player or fetching the linked page inside an assertion.
            parts: prose.entry.parts ? prose.entry.parts.filter(p => p.text || p.rich)
                : prose.entry.text ? [{text: prose.entry.text}] : []
            mentions: prose.entry.mentions || ({})
            noteId: prose.entry.id || ""
            controller: card.controller
            selected: false
            onTextSelected: editor => card.textSelected(prose.entry, editor)
            onContextHandled: card.contextHandled()
            onContextRequested: (editor, link) => card.contextRequested(prose.entry, editor, link)
            onCopied: card.copied()
            onActivated: prose.open()
            onNavigate: url => card.link(url)
        }
    }

    Column {
        id: content
        x: 12
        y: 12
        width: card.width - 24
        spacing: 12
        Status {
            width: content.width
            dataMap: card.claim
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.activated() }
        }
        SubjectLink {
            width: content.width
            key: card.assertion || card.claim.pending ? "" : card.claim.subject || ""
        }
        Loader {
            width: content.width
            active: !!card.claim.pending
            visible: active
            sourceComponent: AbstractButton {
                padding: 16
                implicitHeight: implicitContentHeight + 2 * padding
                Accessible.name: qsTr("View attested note")
                background: Rectangle {
                    radius: 20
                    color: theme.light ? "#ffffff" : "#10171c"
                }
                contentItem: PendingQuote {
                    entry: card.claim.pending || ({})
                    accent: card.blue
                    unit: card.unit
                }
                onClicked: {
                    const ref = card.claim.pending
                    if (ref?.token) card.link("nostr:" + ref.token)
                    else if (ref?.key) card.navigate(ref.key)
                }
            }
        }
        Loader {
            width: content.width
            active: !!card.assertion && !!card.claim.subject
            visible: active
            sourceComponent: Rectangle {
                id: preview
                readonly property var entry: card.assertion || ({})
                implicitHeight: embedded.implicitHeight + 24
                color: theme.light ? "#ffffff" : "#10171c"
                radius: 12
                Column {
                    id: embedded
                    x: 12
                    y: 12
                    width: preview.width - 24
                    spacing: 8
                    RowLayout {
                        width: parent.width
                        spacing: 8
                        Avatar {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            person: preview.entry
                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.profile(preview.entry.author) }
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: preview.entry.name || preview.entry.author || ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: card.muted
                            font.weight: Font.DemiBold
                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.profile(preview.entry.author) }
                        }
                        ToolButton {
                            icon.source: "qrc:/icons/chat.svg"
                            icon.color: card.blue
                            icon.width: 18
                            icon.height: 18
                            Accessible.name: qsTr("View attested note")
                            ToolTip.text: Accessible.name
                            ToolTip.visible: hovered || visualFocus
                            onClicked: card.navigate(card.claim.subject)
                        }
                    }
                    // One assertion deep. Further references stay navigable
                    // without creating recursive delegates or loading more notes.
                    Status {
                        width: embedded.width
                        visible: !!preview.entry.attestation
                        dataMap: preview.entry.attestation || ({})
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.navigate(card.claim.subject) }
                    }
                    SubjectLink {
                        width: embedded.width
                        key: preview.entry.attestation?.subject || ""
                    }
                    Explanation {
                        entry: preview.entry
                        condensed: true
                        onOpen: card.navigate(card.claim.subject)
                    }
                }
            }
        }
        Explanation {
            id: explanation
            entry: card.note
            condensed: card.compact
            onOpen: card.activated()
        }
    }
}
