import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Column {
    id: root
    required property var poll
    property bool pending: false
    property bool busy: false
    property bool current: false
    readonly property bool votersOpen: voters.visible
    function closeVoters() { voters.close() }
    readonly property color ink: theme.light ? "#293945" : "#e5edf2"
    readonly property color muted: theme.light ? "#647582" : "#a8bac6"
    readonly property color blue: theme.light ? "#2479a9" : "#79c4f2"
    readonly property color surface: theme.light ? "#f0f9ff" : "#18232b"
    readonly property var options: poll.options || []
    readonly property var previous: poll.selected || []
    readonly property string signature: JSON.stringify([poll.id, previous])
    property var selected: []
    property double clock: Date.now()
    readonly property bool closed: poll.endsAt != null && clock >= poll.endsAt * 1000
    readonly property bool canVote: !closed && !busy && selected.length > 0
        && (selected.length !== previous.length || selected.some(id => previous.indexOf(id) < 0))
    signal vote(var choices)
    signal profile(string key)
    spacing: 8

    onSignatureChanged: {
        selected = previous.slice()
        clock = Date.now()
    }
    function choose(token) {
        if (closed || busy) return
        if (!poll.multiple) selected = [token]
        else selected = selected.indexOf(token) < 0 ? selected.concat([token]) : selected.filter(id => id !== token)
    }
    function submit() {
        clock = Date.now()
        if (canVote) vote(selected.slice())
    }
    function caption() {
        if (!poll.voters) return qsTr("No votes")
        const count = poll.voters.toLocaleString(Qt.locale(), "f", 0)
        if (poll.limited) return qsTr("%1 votes · partial results").arg(count)
        return poll.voters === 1 ? qsTr("1 vote") : qsTr("%1 votes").arg(count)
    }

    Timer {
        // Wake once at the deadline, rather than polling every visible question.
        interval: Math.max(1, Math.min(2147483647, (root.poll.endsAt || 0) * 1000 - root.clock))
        running: root.poll.endsAt != null && !root.closed
        repeat: true
        onTriggered: root.clock = Date.now()
    }
    Shortcut {
        sequence: "Alt+Return"
        enabled: root.current && root.canVote && !root.votersOpen
        onActivated: root.submit()
    }
    Shortcut {
        sequence: "Alt+V"
        enabled: root.current && root.poll.voters > 0 && !root.votersOpen
        onActivated: voters.open()
    }
    Label {
        visible: root.options.length === 0
        text: qsTr("Unsupported poll")
        color: root.muted
    }
    Repeater {
        model: root.options
        delegate: AbstractButton {
            id: option
            required property int index
            required property var modelData
            readonly property bool chosen: root.selected.indexOf(modelData.token) >= 0
            readonly property real fraction: root.poll.voters ? modelData.count / root.poll.voters : 0
            readonly property bool hasPicture: !!modelData.image
            width: root.width
            padding: 12
            enabled: !root.closed && !root.busy
            Accessible.role: root.poll.multiple ? Accessible.CheckBox : Accessible.RadioButton
            Accessible.checked: chosen
            Accessible.name: (hasPicture ? modelData.alt || qsTr("Image option %1").arg(index + 1)
                                         : modelData.label) + " " + percent.text
            onClicked: root.choose(modelData.token)
            Shortcut {
                sequence: option.index < 9 ? "Alt+" + (option.index + 1) : ""
                enabled: option.index < 9 && root.current && option.enabled && !root.votersOpen
                onActivated: root.choose(option.modelData.token)
            }
            background: Rectangle {
                radius: 12
                color: root.surface
                border.width: option.chosen || option.visualFocus ? 1 : 0
                border.color: root.blue
                Rectangle {
                    width: parent.width * option.fraction
                    height: parent.height
                    radius: 12
                    color: root.blue
                    opacity: 0.16
                }
            }
            contentItem: Column {
                spacing: 8
                Image {
                    id: picture
                    visible: option.hasPicture && status !== Image.Error && !(status === Image.Ready && implicitWidth < 2)
                    width: parent.width
                    height: width / Math.max(0.5, Math.min(3, implicitHeight ? implicitWidth / implicitHeight
                        : option.hasPicture ? imageMedia.aspect(option.modelData.image) : 16/9))
                    source: option.hasPicture ? backend.imageSource(option.modelData.image) : ""
                    asynchronous: true
                    sourceSize: Qt.size(900, 900)
                    fillMode: Image.PreserveAspectFit
                }
                RowLayout {
                    width: parent.width
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: picture.visible ? "" : option.modelData.label
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: root.ink
                    }
                    Text { text: "✓"; color: root.blue; visible: option.chosen }
                    Text {
                        id: percent
                        color: root.muted
                        text: Math.floor(option.fraction * 100) + "%"
                    }
                }
            }
        }
    }
    RowLayout {
        width: root.width
        visible: root.options.length > 0
        AbstractButton {
            Layout.fillWidth: true
            enabled: root.poll.voters > 0
            Accessible.name: qsTr("View votes")
            onClicked: voters.open()
            contentItem: Text {
                text: root.caption()
                color: root.muted
                verticalAlignment: Text.AlignVCenter
                topPadding: 14
                bottomPadding: 14
            }
        }
        Label { visible: root.closed; text: qsTr("Closed"); color: root.muted }
        BusyIndicator {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            running: root.pending && !root.closed
            visible: running
            Accessible.name: qsTr("Submitting vote")
        }
        ToolButton {
            visible: !root.closed && !root.pending
            enabled: root.canVote
            implicitWidth: 48
            implicitHeight: 48
            Accessible.name: qsTr("Vote")
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: Accessible.name
            onClicked: root.submit()
            icon.source: "icons/check.svg"
            icon.color: root.canVote ? (theme.light ? "#ffffff" : "#082f46") : root.muted
            background: Rectangle {
                anchors.centerIn: parent
                width: 40
                height: 40
                radius: 20
                color: root.canVote ? root.blue : root.surface
            }
        }
    }

    Popup {
        id: voters
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(480, parent ? parent.width - 30 : 480)
        height: Math.min(600, parent ? parent.height - 44 : 600, Math.max(156, voterList.contentHeight + 84))
        padding: 18
        modal: true
        Overlay.modal: Rectangle { color: "#85000000" }
        focus: true
        onOpened: {
            voterList.forceActiveFocus()
            voterList.report()
        }
        onClosed: voterList.release()
        Component.onDestruction: if (visible) voterList.release()
        background: Rectangle { radius: 22; color: theme.light ? "#f5fafd" : "#18232b" }
        contentItem: ColumnLayout {
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: root.caption()
                    font.weight: Font.DemiBold
                    color: root.ink
                }
                ToolButton {
                    icon.source: "icons/close.svg"
                    icon.color: root.muted
                    Accessible.name: qsTr("Close")
                    onClicked: voters.close()
                }
            }
            ListView {
                id: voterList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                // Keep delegates and keyboard position when a profile arrives.
                model: voters.visible ? root.poll.voters || 0 : 0
                property string reportedPoll: ""
                function release() {
                    if (reportedPoll) backend.focusVoters(reportedPoll, 0, 0)
                    reportedPoll = ""
                }
                function report() {
                    if (!voters.visible || !count || !root.poll.id) { release(); return }
                    const top = Math.max(originY, contentY)
                    const first = indexAt(1, top + 0.5)
                    if (first < 0) return
                    let end = first
                    while (end < count && end < first + 24) {
                        const row = itemAtIndex(end)
                        if (!row || row.y >= contentY + height) break
                        ++end
                    }
                    if (end > first) {
                        reportedPoll = root.poll.id
                        backend.focusVoters(reportedPoll, first, end - first)
                    }
                }
                onContentYChanged: Qt.callLater(report)
                onHeightChanged: Qt.callLater(report)
                onContentHeightChanged: Qt.callLater(report)
                onCountChanged: Qt.callLater(report)
                keyNavigationWraps: false
                Keys.onReturnPressed: if (currentIndex >= 0) {
                    const author = root.poll.ballots[currentIndex].author
                    voters.close()
                    root.profile(author)
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_J) incrementCurrentIndex()
                    else if (event.key === Qt.Key_K) decrementCurrentIndex()
                    else return
                    event.accepted = true
                }
                ScrollBar.vertical: ScrollBar {}
                delegate: AbstractButton {
                    id: person
                    required property int index
                    readonly property var modelData: root.poll.ballots?.[index] || {name: "", choices: []}
                    width: voterList.width
                    padding: 10
                    Accessible.name: modelData.name
                    function openProfile() {
                        const author = modelData.author
                        voters.close()
                        root.profile(author)
                    }
                    onClicked: openProfile()
                    background: Rectangle {
                        color: person.ListView.isCurrentItem || person.hovered ? Qt.alpha(root.blue, 0.13) : "transparent"
                        radius: 12
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 18
                            color: root.surface
                            Text {
                                anchors.centerIn: parent
                                text: person.modelData.name.slice(0, 1)
                                textFormat: Text.PlainText
                                color: root.blue
                            }
                            AvatarPicture { url: person.modelData.avatar || "" }
                        }
                        Column {
                            Layout.fillWidth: true
                            spacing: 5
                            Text {
                                width: parent.width
                                text: person.modelData.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.weight: Font.DemiBold
                                color: root.ink
                            }
                            Repeater {
                                model: root.options.filter(o => person.modelData.choices.indexOf(o.token) >= 0)
                                delegate: Column {
                                    id: answer
                                    required property var modelData
                                    width: parent.width
                                    Image {
                                        id: thumbnail
                                        visible: !!answer.modelData.image && status === Image.Ready && implicitWidth > 1
                                        source: answer.modelData.image ? backend.imageSource(answer.modelData.image) : ""
                                        width: 64
                                        height: 64
                                        sourceSize: Qt.size(128, 128)
                                        fillMode: Image.PreserveAspectFit
                                        asynchronous: true
                                        Accessible.name: answer.modelData.alt || answer.modelData.label
                                    }
                                    Text {
                                        width: parent.width
                                        visible: !thumbnail.visible
                                        text: answer.modelData.label
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                        color: root.muted
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
